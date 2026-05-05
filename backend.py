#!/usr/bin/env python3
"""
backend.py  —  Gemini-powered AI backend for the Hospital RPG C++ app.

Run:
    python backend.py

Install dependencies:
    pip install flask google-generativeai

Set your Gemini API key BEFORE running:
    Windows : set  GEMINI_API_KEY=YOUR_KEY_HERE
    Linux   : export GEMINI_API_KEY=YOUR_KEY_HERE

NOTE: "gemini-3.1-flash" does not exist yet. This backend uses
      "gemini-2.0-flash" — the latest stable flash model as of 2025.
      Change GEMINI_MODEL below when a newer version is released.
"""

import os
import logging
from flask import Flask, request, jsonify
import google.generativeai as genai
from flask_cors import CORS

# ── Configuration ────────────────────────────────────────────────────────────
GEMINI_API_KEY = os.environ.get("GEMINI_API_KEY", "YOUR_API_KEY_HERE")
GEMINI_MODEL   = "gemini-3-flash-preview"   # ← change here when upgrading
HOST           = "127.0.0.1"
PORT           = 5000
# ─────────────────────────────────────────────────────────────────────────────

logging.basicConfig(
    level=logging.INFO,
    format="%(asctime)s  [%(levelname)s]  %(message)s",
    datefmt="%H:%M:%S",
)
log = logging.getLogger(__name__)

# Configure the Gemini SDK
genai.configure(api_key=GEMINI_API_KEY)

app = Flask(__name__)
CORS(app)

# ── Message Converter ────────────────────────────────────────────────────────
def parse_messages(messages: list[dict]) -> tuple[str, list[dict], str]:
    """
    Convert the OpenAI-style message list sent by the C++ client into the
    three components that Gemini needs:
        system_prompt  – passed as system_instruction to the model
        history        – list of prior turns  [{role, parts}, ...]
        last_user_msg  – the current user turn to send now

    Gemini roles:  'user'  |  'model'   (NOT 'assistant')
    """
    system_prompt = ""
    history: list[dict] = []
    last_user_msg = ""

    for msg in messages:
        role    = msg.get("role", "")
        content = msg.get("content", "")

        if role == "system":
            # Gemini takes the system prompt separately via system_instruction
            system_prompt = content

        elif role == "user":
            history.append({"role": "user",  "parts": [content]})
            last_user_msg = content   # keep track of the latest user turn

        elif role == "assistant":
            # OpenAI calls it 'assistant', Gemini calls it 'model'
            history.append({"role": "model", "parts": [content]})

    # The very last user message is the *current* prompt – pop it out of history
    # so it is sent as the active message, not as a historical turn.
    if history and history[-1]["role"] == "user":
        last_user_msg = history.pop()["parts"][0]

    return system_prompt, history, last_user_msg


# ── Routes ───────────────────────────────────────────────────────────────────
@app.route("/chat", methods=["POST"])
def chat():
    """
    Endpoint called by the C++ app via libcurl.
    Expected request body:
        { "messages": [ {"role": "...", "content": "..."}, ... ] }
    Returns:
        { "response": "<AI reply text>" }
    """
    try:
        data     = request.get_json(force=True, silent=True)
        if not data:
            return jsonify({"response": "[AI Error: invalid JSON body]"}), 400

        messages = data.get("messages", [])
        if not messages:
            return jsonify({"response": "[AI Error: no messages provided]"}), 400

        system_prompt, history, user_message = parse_messages(messages)

        if not user_message:
            return jsonify({"response": "[AI Error: no user message found]"}), 400

        # Build a fresh model instance with the system instruction for this call
        model = genai.GenerativeModel(
            model_name=GEMINI_MODEL,
            system_instruction=system_prompt if system_prompt else None,
            generation_config=genai.GenerationConfig(
                temperature=0.7,
                max_output_tokens=512,
            ),
        )

        chat_session = model.start_chat(history=history)
        response     = chat_session.send_message(user_message)
        reply_text   = response.text.strip()

        log.info("Gemini OK  (%d chars) | user='%.60s...'", len(reply_text), user_message)
        return jsonify({"response": reply_text})

    except genai.types.generation_types.BlockedPromptException:
        log.warning("Prompt blocked by Gemini safety filters.")
        return jsonify({"response": "[AI: Request blocked by safety filters.]"}), 200

    except genai.types.generation_types.StopCandidateException as e:
        log.warning("StopCandidateException: %s", e)
        return jsonify({"response": "[AI: Response was cut short by safety filters.]"}), 200

    except Exception as e:
        log.error("Unexpected error: %s", e)
        return jsonify({"response": f"[AI Error: {str(e)}]"}), 500


@app.route("/health", methods=["GET"])
def health():
    """Quick health-check endpoint. Useful for testing connectivity."""
    return jsonify({"status": "ok", "model": GEMINI_MODEL, "port": PORT})


# ── Entry Point ───────────────────────────────────────────────────────────────
if __name__ == "__main__":
    if GEMINI_API_KEY == "YOUR_API_KEY_HERE":
        log.warning("=" * 60)
        log.warning("  GEMINI_API_KEY is not set!")
        log.warning("  Set the environment variable and restart.")
        log.warning("  Windows : set  GEMINI_API_KEY=your_key")
        log.warning("  Linux   : export GEMINI_API_KEY=your_key")
        log.warning("=" * 60)
    else:
        log.info("Gemini API key loaded OK.")

    log.info("Hospital RPG backend starting on %s:%d  (model: %s)", HOST, PORT, GEMINI_MODEL)
    # debug=False for production; set True only when developing
    app.run(host=HOST, port=PORT, debug=False)