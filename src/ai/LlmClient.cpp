#include "LlmClient.h"
#include "Vendor/nlohmann/json.hpp"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <winhttp.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <mutex>
#include <set>
#include <sstream>
#include <thread>

namespace fs = std::filesystem;
using nlohmann::json;
using Clock = std::chrono::steady_clock;

namespace ai {

// The model shares the GPU (and CPU) with the game's rendering. Let the game go first: the server's
// CPU threads run below normal and its GPU work is scheduled below normal (WDDM priority class, the
// knob OBS uses for the other direction). A reply then takes a few ms longer instead of a frame.
static void YieldToGame(HANDLE process) {
    SetPriorityClass(process, BELOW_NORMAL_PRIORITY_CLASS);
    using SetGpuPriority = LONG(APIENTRY*)(HANDLE, int);
    if (HMODULE gdi = LoadLibraryW(L"gdi32.dll"))
        if (auto set = reinterpret_cast<SetGpuPriority>(GetProcAddress(gdi, "D3DKMTSetProcessSchedulingPriorityClass")))
            set(process, 1); // D3DKMT_SCHEDULINGPRIORITYCLASS_BELOW_NORMAL
}

static void ReadConfig(const json& j, LlmConfig& c) {
    if (j.contains("servers")) c.servers = j.at("servers").get<std::vector<std::string>>();
    // "model" is a path, or a list of paths: the first file that exists wins (the fine-tuned model
    // first, the stock one as a fallback), so dropping a new .gguf into models/ is enough.
    if (j.contains("model") && j.at("model").is_array()) {
        const auto list = j.at("model").get<std::vector<std::string>>();
        std::error_code ec;
        for (const auto& m : list) if (std::filesystem::exists(m, ec)) { c.model = m; break; }
        if (c.model.empty() || !std::filesystem::exists(c.model, ec)) c.model = list.empty() ? c.model : list.back();
    } else c.model = j.value("model", c.model);
    c.modelDir = j.value("modelDir", c.modelDir);
    c.logFile = j.value("logFile", c.logFile);
    c.port = j.value("port", c.port);
    c.gpuLayers = j.value("gpuLayers", c.gpuLayers);
    c.slots = std::max(1, j.value("slots", c.slots));
    c.contextPerSlot = std::max(256, j.value("contextPerSlot", c.contextPerSlot));
    c.maxTokens = j.value("maxTokens", c.maxTokens);
    c.yieldToGame = j.value("yieldToGame", c.yieldToGame);
    c.temperature = j.value("temperature", c.temperature);
    if (j.contains("extraArgs")) c.extraArgs = j.at("extraArgs").get<std::vector<std::string>>();
}

LlmConfig LoadLlmConfig(const std::string& path, std::string& error) {
    LlmConfig c;
    c.servers = {"../tools/llama/llama-server.exe"};
    c.model = "../models/qwen2.5-1.5b-instruct-q4_k_m.gguf";
    std::ifstream in(path);
    if (!in) error = "no " + path + ", using defaults";
    else try { ReadConfig(json::parse(in), c); } catch (const std::exception& e) { error = path + ": " + e.what(); }
    if (const char* model = std::getenv("HEARTH_LLM_MODEL"); model && *model) c.model = model; // try another model quickly
    if (const char* p = std::getenv("HEARTH_LLM_PRIORITY"); p && std::string(p) == "normal") c.yieldToGame = false; // A/B timing
    return c;
}

LlmConfig LoadEmbeddingConfig(const std::string& path, std::string& error) {
    LlmConfig c;
    c.name = "Embed";
    c.embedding = true;
    c.servers = {"../tools/llama/llama-server.exe"};
    c.model = "../models/embed/all-MiniLM-L6-v2-Q8_0.gguf";
    c.modelDir = "../models/embed";
    c.logFile = "../saves/llama-embed.log";
    c.port = 8090;
    c.slots = 1;
    c.contextPerSlot = 512; // MiniLM reads at most 512 tokens
    std::ifstream in(path);
    if (!in) error = "no " + path + ", using defaults";
    else try {
        const json j = json::parse(in);
        if (j.contains("servers")) c.servers = j.at("servers").get<std::vector<std::string>>();
        if (j.contains("embedding")) ReadConfig(j.at("embedding"), c);
    } catch (const std::exception& e) { error = path + ": " + e.what(); }
    return c;
}

static std::wstring Wide(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
    return w;
}

struct LlmClient::Impl {
    LlmConfig config;
    mutable std::mutex mutex;
    std::condition_variable wake;
    std::deque<std::pair<int, LlmRequest>> queue;
    std::vector<LlmEvent> events;
    std::set<int> cancelled;
    std::atomic<bool> stopping{false};
    Status status = Status::Off;
    std::string statusText = "Off";
    int nextId = 1;
    std::thread worker;
    HINTERNET session = nullptr;
    HANDLE process = nullptr, job = nullptr;

    void SetStatus(Status s, std::string text) {
        std::cout << "[" << config.name << "] " << text << std::endl;
        std::lock_guard<std::mutex> lock(mutex);
        status = s; statusText = std::move(text);
    }
    void Push(LlmEvent e) { std::lock_guard<std::mutex> lock(mutex); events.push_back(std::move(e)); }
    bool IsCancelled(int id) { std::lock_guard<std::mutex> lock(mutex); return cancelled.count(id) > 0; }

    // One HTTP exchange. onData gets the body in pieces and returns false to stop reading.
    bool Http(const wchar_t* method, const wchar_t* path, const std::string& body, DWORD& statusCode,
              const std::function<bool(const char*, size_t)>& onData, std::string& error) {
        statusCode = 0;
        HINTERNET connect = WinHttpConnect(session, L"127.0.0.1", INTERNET_PORT(config.port), 0);
        if (!connect) { error = "connect failed"; return false; }
        HINTERNET request = WinHttpOpenRequest(connect, method, path, nullptr, WINHTTP_NO_REFERER,
                                               WINHTTP_DEFAULT_ACCEPT_TYPES, 0);
        bool ok = false;
        if (request) {
            const wchar_t* headers = L"Content-Type: application/json\r\n";
            if (WinHttpSendRequest(request, body.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : headers, body.empty() ? 0 : DWORD(-1L),
                                   body.empty() ? WINHTTP_NO_REQUEST_DATA : LPVOID(body.data()), DWORD(body.size()), DWORD(body.size()), 0) &&
                WinHttpReceiveResponse(request, nullptr)) {
                DWORD size = sizeof(statusCode);
                WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                                    &statusCode, &size, WINHTTP_NO_HEADER_INDEX);
                char buffer[4096];
                ok = true;
                for (;;) {
                    DWORD read = 0;
                    if (!WinHttpReadData(request, buffer, sizeof(buffer), &read)) { ok = false; error = "read failed"; break; }
                    if (read == 0) break;
                    if (!onData(buffer, read)) break;
                }
            } else error = "no answer from llama-server (error " + std::to_string(GetLastError()) + ")";
            WinHttpCloseHandle(request);
        }
        WinHttpCloseHandle(connect);
        return ok;
    }

    bool Healthy() {
        DWORD code = 0; std::string error;
        return Http(L"GET", L"/health", "", code, [](const char*, size_t) { return true; }, error) && code == 200;
    }

    std::string FindModel() {
        std::error_code ec;
        if (fs::exists(config.model, ec)) return config.model;
        for (const auto& e : fs::directory_iterator(config.modelDir, ec))
            if (e.path().extension() == ".gguf") return e.path().string();
        return "";
    }

    bool Launch(std::string& error) {
        std::string exe;
        std::error_code ec;
        for (const auto& s : config.servers) if (fs::exists(s, ec)) { exe = s; break; }
        // The release zips unzip into their own folders: look one level down too.
        const fs::path toolDir = "../tools/llama";
        if (exe.empty())
            for (const auto& e : fs::recursive_directory_iterator(toolDir, ec))
                if (e.path().filename() == "llama-server.exe") { exe = e.path().string(); break; }
        if (exe.empty()) { error = "llama-server.exe not found (put the llama.cpp CUDA build in tools/llama)"; return false; }
        serverExe = exe;
        // The CUDA runtime dlls (cudart zip) may sit in a sibling folder: put every tools/llama folder on the PATH.
        {
            std::wstring path;
            for (const auto& e : fs::recursive_directory_iterator(toolDir, ec))
                if (e.is_directory(ec)) path += fs::absolute(e.path()).wstring() + L";";
            wchar_t current[32767];
            const DWORD n = GetEnvironmentVariableW(L"PATH", current, 32767);
            if (!path.empty() && (n == 0 || std::wstring(current, n).find(path) == std::wstring::npos))
                SetEnvironmentVariableW(L"PATH", (path + std::wstring(current, n)).c_str());
        }
        const std::string model = FindModel();
        if (model.empty()) { error = "no .gguf model in " + config.modelDir; return false; }
        std::ostringstream cmd;
        cmd << '"' << fs::absolute(exe).string() << "\" -m \"" << fs::absolute(model).string() << "\" --host 127.0.0.1 --port "
            << config.port << " -ngl " << config.gpuLayers << " -np " << config.slots << " -c " << config.slots * config.contextPerSlot
            << " --no-webui";
        if (config.embedding) cmd << " --embedding --pooling mean -b " << config.contextPerSlot << " -ub " << config.contextPerSlot;
        for (const auto& a : config.extraArgs) cmd << ' ' << a;
        std::cout << "[" << config.name << "] " << cmd.str() << std::endl;

        SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
        fs::create_directories(fs::path(config.logFile).parent_path(), ec);
        HANDLE log = CreateFileW(Wide(config.logFile).c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                                 CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        STARTUPINFOW si{}; si.cb = sizeof(si);
        if (log != INVALID_HANDLE_VALUE) {
            si.dwFlags = STARTF_USESTDHANDLES;
            si.hStdOutput = si.hStdError = log; si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
        }
        PROCESS_INFORMATION pi{};
        std::wstring line = Wide(cmd.str());
        const std::wstring dir = fs::absolute(exe).parent_path().wstring(); // finds its CUDA dlls
        const BOOL started = CreateProcessW(nullptr, line.data(), nullptr, nullptr, log != INVALID_HANDLE_VALUE,
                                            CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr, dir.c_str(), &si, &pi);
        if (log != INVALID_HANDLE_VALUE) CloseHandle(log);
        if (!started) { error = "could not start " + exe + " (error " + std::to_string(GetLastError()) + ")"; return false; }
        // The server dies with the game, even on a crash.
        job = CreateJobObjectW(nullptr, nullptr);
        if (job) {
            JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
            limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
            SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits));
            AssignProcessToJobObject(job, pi.hProcess);
        }
        if (config.yieldToGame) YieldToGame(pi.hProcess);
        ResumeThread(pi.hThread);
        CloseHandle(pi.hThread);
        process = pi.hProcess;
        return true;
    }

    std::string serverExe;
    // A CUDA build with layers offloaded runs on the GPU.
    std::string Backend() {
        std::error_code ec;
        if (serverExe.empty()) return "external";
        const bool cuda = fs::exists(fs::path(serverExe).parent_path() / "ggml-cuda.dll", ec);
        return cuda && config.gpuLayers > 0 ? "GPU" : "CPU";
    }

    void Run() {
        session = WinHttpOpen(L"HearthAndHarvest/1.0", WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!session) { SetStatus(Status::Failed, "WinHTTP unavailable"); return; }
        WinHttpSetTimeouts(session, 1000, 1000, 5000, 60000);
        SetStatus(Status::Starting, config.embedding ? "Starting the memory index..." : "Starting the villagers' minds...");
        bool launched = false;
        if (!Healthy()) {
            std::string error;
            if (!Launch(error)) { SetStatus(Status::Failed, error); return; }
            launched = true;
            SetStatus(Status::Starting, config.embedding ? "Loading the embedding model..." : "Loading the language model...");
            const auto t0 = Clock::now();
            while (!stopping && !Healthy()) {
                if (WaitForSingleObject(process, 0) == WAIT_OBJECT_0) {
                    SetStatus(Status::Failed, "llama-server stopped while loading; see " + config.logFile); return;
                }
                if (Clock::now() - t0 > std::chrono::seconds(120)) { SetStatus(Status::Failed, "the model took too long to load"); return; }
                std::this_thread::sleep_for(std::chrono::milliseconds(250));
            }
            if (stopping) return;
            const float secs = std::chrono::duration<float>(Clock::now() - t0).count();
            SetStatus(Status::Ready, "Ready (" + Backend() + ", loaded in " + std::to_string(int(secs + .5f)) + " s)");
        } else SetStatus(Status::Ready, "Ready (server already running on port " + std::to_string(config.port) + ")");
        (void)launched;

        while (!stopping) {
            std::pair<int, LlmRequest> item;
            {
                std::unique_lock<std::mutex> lock(mutex);
                wake.wait(lock, [&] { return stopping || !queue.empty(); });
                if (stopping) break;
                item = std::move(queue.front());
                queue.pop_front();
                if (cancelled.count(item.first)) { cancelled.erase(item.first); continue; }
            }
            Generate(item.first, item.second);
        }
    }

    void Embed(int id, const std::string& text) {
        const std::string payload = json{{"input", text}}.dump();
        std::string body, error;
        DWORD code = 0;
        const auto t0 = Clock::now();
        const bool ok = Http(L"POST", L"/v1/embeddings", payload, code, [&](const char* d, size_t n) { body.append(d, n); return true; }, error);
        if (IsCancelled(id)) { std::lock_guard<std::mutex> lock(mutex); cancelled.erase(id); return; }
        if (!ok || code != 200) { Push({LlmEvent::Error, id, ok ? "embedding server answered " + std::to_string(code) + ": " + body.substr(0, 200) : error}); return; }
        LlmEvent e{LlmEvent::Done, id};
        try {
            const json j = json::parse(body);
            e.embedding = j.at("data").at(0).at("embedding").get<std::vector<float>>();
        } catch (const std::exception& ex) { Push({LlmEvent::Error, id, std::string("bad embedding reply: ") + ex.what()}); return; }
        double norm = 0;
        for (float v : e.embedding) norm += double(v) * v;
        if (norm > 0) for (float& v : e.embedding) v = float(v / std::sqrt(norm));
        e.firstTokenMs = std::chrono::duration<float, std::milli>(Clock::now() - t0).count();
        Push(std::move(e));
    }

    void Generate(int id, const LlmRequest& r) {
        if (!r.embedInput.empty()) { Embed(id, r.embedInput); return; }
        json body = {{"stream", true},
                     {"max_tokens", r.maxTokens > 0 ? r.maxTokens : config.maxTokens},
                     {"temperature", r.temperature >= 0 ? r.temperature : config.temperature},
                     {"top_p", 0.9}, {"repeat_penalty", 1.1}, {"cache_prompt", true}};
        json messages = json::array();
        for (const auto& m : r.messages) messages.push_back({{"role", m.role}, {"content", m.content}});
        body["messages"] = messages;
        if (r.slot >= 0) body["id_slot"] = r.slot % std::max(1, config.slots);
        if (!r.stop.empty()) body["stop"] = r.stop;
        if (!r.jsonSchema.empty()) {
            try { body["response_format"] = {{"type", "json_object"}, {"schema", json::parse(r.jsonSchema)}}; }
            catch (const std::exception& e) { Push({LlmEvent::Error, id, std::string("bad json schema: ") + e.what()}); return; }
        }
        const std::string payload = body.dump();

        const auto t0 = Clock::now();
        Clock::time_point tFirst{};
        int tokens = 0;
        std::string pending, finish, errorBody;
        json timings;
        bool done = false;
        DWORD code = 0;
        std::string error;
        const bool ok = Http(L"POST", L"/v1/chat/completions", payload, code, [&](const char* data, size_t size) {
            if (IsCancelled(id)) return false;
            if (code != 200) { errorBody.append(data, size); return true; }
            pending.append(data, size);
            size_t eol;
            while ((eol = pending.find('\n')) != std::string::npos) {
                std::string line = pending.substr(0, eol);
                pending.erase(0, eol + 1);
                if (!line.empty() && line.back() == '\r') line.pop_back();
                if (line.rfind("data: ", 0) != 0) continue;
                const std::string data = line.substr(6);
                if (data == "[DONE]") { done = true; return false; }
                try {
                    const json chunk = json::parse(data);
                    if (chunk.contains("timings")) timings = chunk["timings"];
                    if (!chunk.contains("choices") || chunk["choices"].empty()) continue;
                    const auto& choice = chunk["choices"][0];
                    if (choice.contains("finish_reason") && choice["finish_reason"].is_string()) finish = choice["finish_reason"];
                    if (choice.contains("delta") && choice["delta"].contains("content") && choice["delta"]["content"].is_string()) {
                        const std::string text = choice["delta"]["content"];
                        if (text.empty()) continue;
                        if (tokens++ == 0) tFirst = Clock::now();
                        Push({LlmEvent::Token, id, text});
                    }
                } catch (...) { /* a malformed chunk: skip it */ }
            }
            return true;
        }, error);
        if (IsCancelled(id)) { std::lock_guard<std::mutex> lock(mutex); cancelled.erase(id); return; }
        if (!ok && !done) { Push({LlmEvent::Error, id, error.empty() ? "connection lost" : error}); return; }
        if (code != 200) { Push({LlmEvent::Error, id, "server answered " + std::to_string(code) + ": " + errorBody.substr(0, 300)}); return; }
        LlmEvent e{LlmEvent::Done, id};
        const auto tEnd = Clock::now();
        e.tokens = tokens;
        e.truncated = finish == "length";
        e.firstTokenMs = tokens ? std::chrono::duration<float, std::milli>(tFirst - t0).count() : 0;
        const float genSecs = tokens > 1 ? std::chrono::duration<float>(tEnd - tFirst).count() : 0;
        e.tokensPerSecond = genSecs > 0 ? (tokens - 1) / genSecs : 0;
        if (timings.is_object()) {
            e.promptTokens = timings.value("prompt_n", 0);
            e.cachedTokens = timings.value("cache_n", 0);
            e.promptMs = timings.value("prompt_ms", 0.0f);
            if (timings.value("predicted_per_second", 0.0) > 0) e.tokensPerSecond = timings.value("predicted_per_second", 0.0f);
        }
        Push(e);
    }
};

LlmClient::LlmClient() : impl(std::make_unique<Impl>()) {}
LlmClient::~LlmClient() { Stop(); }

void LlmClient::Start(const LlmConfig& config) {
    if (impl->worker.joinable()) return;
    impl->config = config;
    impl->stopping = false;
    impl->worker = std::thread([this] { impl->Run(); });
}

void LlmClient::Stop() {
    impl->stopping = true;
    impl->wake.notify_all();
    if (impl->worker.joinable()) impl->worker.join();
    if (impl->session) { WinHttpCloseHandle(impl->session); impl->session = nullptr; }
    if (impl->process) { TerminateProcess(impl->process, 0); CloseHandle(impl->process); impl->process = nullptr; }
    if (impl->job) { CloseHandle(impl->job); impl->job = nullptr; }
    std::lock_guard<std::mutex> lock(impl->mutex);
    impl->status = Status::Off;
}

LlmClient::Status LlmClient::GetStatus() const { std::lock_guard<std::mutex> lock(impl->mutex); return impl->status; }
std::string LlmClient::StatusText() const { std::lock_guard<std::mutex> lock(impl->mutex); return impl->statusText; }
const LlmConfig& LlmClient::Config() const { return impl->config; }

int LlmClient::Submit(LlmRequest request) {
    std::lock_guard<std::mutex> lock(impl->mutex);
    const int id = impl->nextId++;
    impl->queue.emplace_back(id, std::move(request));
    impl->wake.notify_one();
    return id;
}

void LlmClient::Cancel(int request) {
    std::lock_guard<std::mutex> lock(impl->mutex);
    impl->cancelled.insert(request);
}

std::vector<LlmEvent> LlmClient::Poll() {
    std::lock_guard<std::mutex> lock(impl->mutex);
    std::vector<LlmEvent> out;
    out.swap(impl->events);
    return out;
}

} // namespace ai
