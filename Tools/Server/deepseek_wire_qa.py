"""Loopback-only HTTP fixture for the isolated AITown.Integration.DeepSeek test.
It never reads a real key, accesses the database, or initiates network requests.
"""

import json
from http.server import BaseHTTPRequestHandler, HTTPServer


def decide(request):
    assert request["model"] == "deepseek-flash" and request["stream"] is False
    assert request["thinking"] == {"type": "disabled"}
    assert request["response_format"] == {"type": "json_object"}
    system, user = request["messages"]
    assert system["role"] == "system" and "JSON" in system["content"]
    assert user["role"] == "user"
    data = json.loads(user["content"])
    context = data["environment"]
    assert data["persona"] and data["rules"] and isinstance(data["history"], list)
    actions = data["capabilities"]
    if data["decision"] == "plan":
        assert request["max_tokens"] == 900 and "Accept" not in actions
        assert context["wheat"] == 1 and context["coins"] == 3 and "quote" not in context
        buyer, = context["buyers"]
        assert set(buyer) == {"buyer", "item"} and buyer["item"] == "Wheat"
        return {
            "goal": "完成午餐",
            "summary": "询价后用卖麦的收入买饭",
            "actions": [
                {"action": "Inquire", "params": buyer},
                {"action": "BuyFood", "params": {"item": "Bread", "quantity": 1}},
                {"action": "Eat", "params": {"item": "Bread"}},
            ],
        }
    assert data["decision"] == "immediate" and request["max_tokens"] == 160
    assert [s["action"] for s in data["remaining"]] == ["BuyFood", "Eat"]
    bid = context["quote"]
    assert set(bid) == {"item", "offer", "rounds", "limit", "locked", "canCounter"}
    if bid["locked"]:
        assert set(actions) == {"Accept", "Decline"} and not bid["canCounter"]
        assert bid["offer"] == 8 and bid["locked"] == 1
        return {"action": "Accept", "params": {"quantity": 1}}
    assert set(actions) == {"Accept", "Decline", "CounterOffer"} and bid["canCounter"]
    ask = {6: 10, 7: 8}[bid["offer"]]
    return {"action": "CounterOffer", "params": {"quantity": 1, "ask": ask}}


class Fixture(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_POST(self):
        if self.path != "/chat/completions" or self.headers.get("Authorization") != "Bearer local-test-only":
            self.send_error(403)
            return
        try:
            size = int(self.headers["Content-Length"])
            assert 0 < size <= 131072 and self.headers.get_content_type() == "application/json"
            answer = decide(json.loads(self.rfile.read(size)))
        except (AssertionError, KeyError, ValueError, TypeError) as error:
            import traceback
            print("fixture rejected request at line", traceback.extract_tb(error.__traceback__)[-1].lineno, flush=True)
            self.send_error(422)
            return
        content = json.dumps(answer, ensure_ascii=False)
        body = json.dumps({"choices": [{"finish_reason": "stop", "message": {
            "role": "assistant", "content": content}}]}, ensure_ascii=False).encode("utf-8")
        print("loopback validated", answer.get("action", "plan"), flush=True)
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


def create_fixture():
    return HTTPServer(("127.0.0.1", 17894), Fixture)


if __name__ == "__main__":
    with create_fixture() as fixture:
        fixture.serve_forever()
