#pragma once
#include <memory>
#include <string>
#include <vector>

// Talks to a local llama.cpp server (llama-server.exe, 64-bit, CUDA) over http://127.0.0.1.
// The game is a 32-bit build, so the model cannot run in-process: the client starts the
// server hidden in the background, waits until the model is loaded, and streams replies.
// All network work happens on one worker thread; the game thread only calls Submit/Poll.
namespace ai {

struct LlmConfig {
    std::string name = "LLM";           // log prefix
    bool embedding = false;             // run the server in embedding mode (--embedding --pooling mean)
    std::vector<std::string> servers;   // llama-server.exe candidates, first existing wins
    std::string model;                  // .gguf path; if missing, the first .gguf in modelDir
    std::string modelDir = "../models";
    std::string logFile = "../saves/llama-server.log";
    int port = 8089;
    int gpuLayers = 99;
    int slots = 6;                      // one KV-cache slot per villager keeps each persona prefix warm
    int contextPerSlot = 2048;
    int maxTokens = 64;
    bool yieldToGame = true;       // run the server below the game's CPU and GPU priority (llm.json "yieldToGame")
    float temperature = .7f;
    std::vector<std::string> extraArgs; // appended to the server command line
};
// Reads assets/ai/llm.json; missing fields keep their defaults.
LlmConfig LoadLlmConfig(const std::string& path, std::string& error);
// The "embedding" block of the same file: a second, small server that turns text into vectors.
LlmConfig LoadEmbeddingConfig(const std::string& path, std::string& error);

struct ChatMessage { std::string role, content; }; // role: system | user | assistant

struct LlmRequest {
    std::vector<ChatMessage> messages;
    int maxTokens = -1;            // -1: config default
    float temperature = -1;        // <0: config default
    int slot = -1;                 // KV-cache slot to use (-1: server picks)
    std::string jsonSchema;        // tier 2: constrain the reply to this JSON schema (empty = free text)
    std::vector<std::string> stop;
    std::string embedInput;        // non-empty: ask the embedding server for this text's vector instead
};

struct LlmEvent {
    enum Kind { Token, Done, Error } kind = Token;
    int request = 0;
    std::string text;              // Token: the new text. Error: what went wrong.
    float firstTokenMs = 0;        // Done: submit -> first token
    float tokensPerSecond = 0;     // Done: generation speed after the first token
    int tokens = 0;                // Done: tokens generated
    bool truncated = false;        // Done: stopped at maxTokens
    int promptTokens = 0;          // Done (server timings): prompt tokens processed this time
    int cachedTokens = 0;          // Done (server timings): prompt tokens reused from the KV cache
    float promptMs = 0;            // Done (server timings): time spent on the prompt
    std::vector<float> embedding;  // Done (embedInput requests): unit-length vector
};

class LlmClient {
public:
    enum class Status { Off, Starting, Ready, Failed };
    LlmClient();
    ~LlmClient();
    LlmClient(const LlmClient&) = delete;
    LlmClient& operator=(const LlmClient&) = delete;

    // Starts the worker: connects to a running server on the port or launches one. Non-blocking.
    void Start(const LlmConfig& config);
    void Stop();                            // also ends the server this client launched
    Status GetStatus() const;
    std::string StatusText() const;         // "Loading the model...", "Ready (CUDA)", the failure reason

    int Submit(LlmRequest request);         // returns a request id (> 0)
    void Cancel(int request);               // drops its remaining tokens
    std::vector<LlmEvent> Poll();           // events since the last call, in order
    const LlmConfig& Config() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace ai
