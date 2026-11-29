# PS3 ChatGPT Bridge

This service receives PS3 chat requests and forwards them to OpenRouter. It is designed to run on a cloud host such as Render.

## Endpoints

- `GET /health` — health check; does not reveal secrets.
- `POST /v1/chat` — authenticated chat request.

Example request:

```http
POST /v1/chat
Authorization: Bearer YOUR_PS3_BRIDGE_TOKEN
Content-Type: application/json
```

```json
{
  "messages": [
    {"role": "user", "content": "Olá!"},
    {"role": "assistant", "content": "Olá! Como posso ajudar?"},
    {"role": "user", "content": "Explique o PS3."}
  ]
}
```

Example response:

```json
{"ok": true, "reply": "Resposta do modelo..."}
```

A simpler request with a single `message` string is also accepted.

## Deploy on Render

1. Create a new Web Service from this GitHub repository.
2. Render detects `render.yaml`.
3. Set `OPENROUTER_API_KEY` in Render's secret environment variables using the key managed by the adult account holder.
4. Keep the generated `PS3_BRIDGE_TOKEN` secret. The PS3 client will need this separate bridge token; never put the OpenRouter key in the PS3 app.
5. Deploy and test `/health`.

The default model can be changed with `OPENROUTER_MODEL` in Render's environment settings. Availability and free-model limits are controlled by OpenRouter and may change.

## Security

- Never commit API keys, bridge tokens, or local environment files.
- Use HTTPS when calling the deployed service.
- The bridge token authenticates the PS3 client to this service.
- Do not share the Render environment values publicly.
