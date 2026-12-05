"""Try Mara's accept_job contract against a local llama.cpp server; no game writes."""
import argparse
import json
from pathlib import Path
import secrets
import socket
import subprocess
import time
from urllib.error import HTTPError, URLError
from urllib.request import build_opener, ProxyHandler, Request


ROOT = Path(__file__).resolve().parents[1]
CACHE = ROOT / "build/qwen-demo"


def read_json(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--server", type=Path, default=CACHE / "llama/llama-server.exe")
    parser.add_argument("--model", type=Path, default=CACHE / "mara-qwen-q8.gguf")
    args = parser.parse_args()
    for file in (args.server, args.model):
        if not file.is_file():
            parser.error(f"Missing {file}; supply --server and --model paths.")

    traits = read_json(ROOT / "assets/personas/npc_01.json")
    spec = next(t for t in read_json(ROOT / "docs/npc-job-tools.json")["tools"]
                if t["name"] == "accept_job")
    tool = {"type": "function", "function": {"name": spec["name"],
            "description": spec["description"], "parameters": spec["inputSchema"]}}
    offers = {"demo-A": {"action": "water", "x": 14, "z": 16},
              "demo-B": {"action": "water", "x": 13, "z": 15}}
    messages = [
        {"role": "system", "content": "You play a farmer in a local test. Choose among the "
         "offered jobs using the farmer's persona. Accepting a job does not complete it."},
        {"role": "user", "content": f"You are {traits['name']}. Persona: {traits['persona']} "
         f"You are tending row z=15. These two offers are equally urgent: {json.dumps(offers)}. "
         "Use the available tool to accept one job."},
    ]

    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    key = secrets.token_hex(24)
    local = build_opener(ProxyHandler({}))

    def request(endpoint, payload=None, timeout=180):
        req = Request(f"http://127.0.0.1:{port}/{endpoint}",
                      data=json.dumps(payload).encode() if payload is not None else None,
                      headers={"Content-Type": "application/json", "Authorization": "Bearer " + key})
        with local.open(req, timeout=timeout) as response:
            return json.load(response)

    def chat(**extra):
        result = request("v1/chat/completions", {"model": "mara-demo", "messages": messages,
                         "temperature": 0, "seed": 42, "max_tokens": 192, **extra})
        return result["choices"][0]["message"]

    CACHE.mkdir(parents=True, exist_ok=True)
    log_path = CACHE / "server.log"
    with log_path.open("w", encoding="utf-8") as log:
        server = subprocess.Popen([str(args.server.resolve()), "-m", str(args.model.resolve()),
            "--host", "127.0.0.1", "--port", str(port), "--api-key", key, "--alias", "mara-demo",
            "--jinja", "-c", "2048", "-np", "1", "-t", "4", "-b", "128", "--no-warmup"],
            stdout=log, stderr=subprocess.STDOUT,
            creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
        try:
            deadline = time.monotonic() + 180
            while True:
                if server.poll() is not None or time.monotonic() >= deadline:
                    raise RuntimeError(f"llama-server did not become ready; see {log_path}")
                try:
                    if request("health", timeout=2).get("status") == "ok":
                        break
                except (URLError, TimeoutError):
                    pass
                time.sleep(.35)
            reply = chat(tools=[tool], tool_choice="auto")
            calls = reply.get("tool_calls") or []
            if len(calls) != 1 or calls[0]["function"]["name"] != "accept_job":
                raise ValueError(f"Expected one structured accept_job call, got: {reply}")
            call = calls[0]
            params = json.loads(call["function"]["arguments"])
            if not isinstance(params, dict) or set(params) != {"offerId"}:
                raise ValueError(f"Invalid arguments: {params}")
            offer_id = params["offerId"]
            if not isinstance(offer_id, str) or offer_id not in offers:
                raise ValueError(f"Unknown offer: {offer_id}")
            # The only handler: assign a fixture job in this process. No engine or save access.
            job = {"id": "demo-job-1", **offers[offer_id]}
            result = {"accepted": True, "jobId": job["id"]}
            print(f"Qwen tool call: accept_job({json.dumps(params)})", flush=True)
            print(f"Local result: {json.dumps(result)}; demo assignment: {job}", flush=True)
            messages.extend([{"role": "assistant", "content": reply.get("content") or "", "tool_calls": calls},
                             {"role": "tool", "tool_call_id": call["id"], "content": json.dumps(result)},
                             {"role": "user", "content": "In one sentence, report the accepted job and tile."}])
            print("Qwen:", chat()["content"])
        except HTTPError as exc:
            raise RuntimeError(f"llama-server HTTP {exc.code}: {exc.read().decode(errors='replace')}") from exc
        finally:
            server.terminate()
            try:
                server.wait(timeout=10)
            except subprocess.TimeoutExpired:
                server.kill()
                server.wait()


if __name__ == "__main__":
    main()
