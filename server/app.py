import os
import secrets
from flask import Flask, jsonify, request
import requests

app = Flask(__name__)
app.config["MAX_CONTENT_LENGTH"] = 64 * 1024

OPENROUTER_URL = "https://openrouter.ai/api/v1/chat/completions"
MAX_MESSAGES = 24
MAX_MESSAGE_CHARS = 6000


@app.get("/health")
def health():
    return jsonify({"ok": True, "service": "ps3-chatgpt-bridge"})


@app.post("/v1/chat")
def chat():
    bridge_token = os.environ.get("PS3_BRIDGE_TOKEN", "")
    api_key = os.environ.get("OPENROUTER_API_KEY", "")
    model = os.environ.get("OPENROUTER_MODEL", "openai/gpt-oss-20b:free")

    if not bridge_token or not api_key:
        return jsonify({"error": "Server secrets are not configured"}), 503

    auth = request.headers.get("Authorization", "")
    supplied = auth[7:] if auth.startswith("Bearer ") else ""
    if not supplied or not secrets.compare_digest(supplied, bridge_token):
        return jsonify({"error": "Unauthorized"}), 401

    body = request.get_json(silent=True) or {}
    incoming = body.get("messages")

    if not isinstance(incoming, list) or not incoming:
        message = body.get("message")
        if not isinstance(message, str) or not message.strip():
            return jsonify({"error": "Send a non-empty message"}), 400
        incoming = [{"role": "user", "content": message}]

    if len(incoming) > MAX_MESSAGES:
        return jsonify({"error": "Too many messages"}), 400

    messages = []
    for item in incoming:
        if not isinstance(item, dict):
            return jsonify({"error": "Invalid message format"}), 400
        role = item.get("role")
        content = item.get("content")
        if role not in ("user", "assistant") or not isinstance(content, str):
            return jsonify({"error": "Invalid message role or content"}), 400
        content = content.strip()
        if not content or len(content) > MAX_MESSAGE_CHARS:
            return jsonify({"error": "Message is empty or too long"}), 400
        messages.append({"role": role, "content": content})

    try:
        response = requests.post(
            OPENROUTER_URL,
            headers={
                "Authorization": f"Bearer {api_key}",
                "Content-Type": "application/json",
                "HTTP-Referer": os.environ.get("APP_PUBLIC_URL", "https://github.com"),
                "X-Title": "PS3 ChatGPT Bridge",
            },
            json={"model": model, "messages": messages, "stream": False},
            timeout=(10, 75),
        )
        response.raise_for_status()
        data = response.json()
        reply = data["choices"][0]["message"]["content"]
        if not isinstance(reply, str) or not reply.strip():
            return jsonify({"error": "The AI returned an empty response"}), 502
        return jsonify({"ok": True, "reply": reply})
    except requests.Timeout:
        return jsonify({"error": "AI request timed out"}), 504
    except requests.RequestException:
        return jsonify({"error": "AI provider request failed"}), 502
    except (KeyError, IndexError, TypeError, ValueError):
        return jsonify({"error": "Unexpected AI provider response"}), 502


if __name__ == "__main__":
    app.run(host="0.0.0.0", port=int(os.environ.get("PORT", "10000")))
