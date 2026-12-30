"""Loopback-only HTTP fixture for the isolated AITown.Integration.DeepSeek test.
It never reads a real key, accesses the database, or initiates network requests.
"""

import argparse
import json
from http.server import BaseHTTPRequestHandler, HTTPServer


def recovery_plan(data):
    """Force two different server failures, then exercise a replacement queue."""
    context = data["environment"]
    failure = data["failure"]
    plan, done, failed = failure["originalPlan"], failure["completedActions"], failure["failedAction"]
    assert data["trigger"] == "failure" and data["currentGoal"] == plan["goal"] and plan["summary"]
    assert data["remaining"] == [] and "quote" not in context and context["buyers"] == []
    assert context["coins"] == 3 and context["wheat"] == 1 and not context["fed"] and not context["bread"]
    assert failed["phase"] == "validation" and failed["status"] == "rejected" and not failed["immediate"]
    assert failed["reason"] in data["feedback"] == data["history"][-1]["detail"]
    if failed["action"] == "BuyFood":
        assert failed["step"] == 2 and failed["reason"] == "金币不足"
        assert failed["params"] == {"item": "Bread", "quantity": 1}
        assert [s["action"] for s in plan["actions"]] == ["Inquire", "BuyFood", "Eat"]
        assert [s["action"] for s in done] == ["Inquire", "Decline"]
        assert done[0]["params"] == plan["actions"][0]["params"] and "6 金" in done[0]["result"]
        assert done[1]["immediate"] and "放弃" in done[1]["result"]
        return {"goal": "捕鱼", "summary": "尝试撒网", "actions": [{"action": "Fish", "params": {}}]}
    assert failed["step"] == 1 and failed["action"] == "Fish" and failed["reason"] == "体力不足"
    assert not done and plan == {"goal": "捕鱼", "summary": "尝试撒网", "actions": [{"action": "Fish", "params": {}}]}
    return {"goal": "午餐", "summary": "通过商店交易购买面包", "actions": [
        {"action": "Sell", "params": {"item": "Wheat", "quantity": 1}},
        {"action": "BuyFood", "params": {"item": "Bread", "quantity": 1}},
        {"action": "Eat", "params": {"item": "Bread"}},
    ]}


def decide(request, recovery=False):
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
    assert context["stamina"] == 0 and not context["canPlant"] and not context["canFish"]
    assert "power 是当前力量" in data["rules"] and "stamina 是剩余体力" in data["rules"]
    assert "无需背包材料" in data["rules"]
    if "failure" in data:
        assert recovery and data["decision"] == "plan" and request["max_tokens"] == 900
        return recovery_plan(data)
    buyer, = context["buyers"]
    assert set(buyer) == {"buyer", "name", "item"} and buyer["item"] == "Wheat"
    assert buyer["name"] == "老周" and buyer["buyer"] > 0
    if data["decision"] == "plan":
        assert request["max_tokens"] == 900 and "Accept" not in actions
        assert context["wheat"] == 1 and context["coins"] == 3 and "quote" not in context
        return {
            "goal": "完成午餐",
            "summary": "手中3金不够购买5金面包，先向有需求的居民卖麦。",
            "actions": [
                {"action": "Inquire", "params": {"buyer": buyer["buyer"], "item": buyer["item"]}},
                {"action": "BuyFood", "params": {"item": "Bread", "quantity": 1}},
                {"action": "Eat", "params": {"item": "Bread"}},
            ],
        }
    assert data["decision"] == "immediate" and request["max_tokens"] == 160
    assert [s["action"] for s in data["remaining"]] == ["BuyFood", "Eat"]
    bid = context["quote"]
    assert set(bid) == {"buyer", "item", "offer", "rounds", "limit", "locked", "canCounter"}
    assert bid["buyer"] == buyer["buyer"] and bid["item"] == buyer["item"]
    if recovery:
        assert bid["offer"] == 6
        return {"action": "Decline", "params": {}}
    if bid["locked"]:
        assert set(actions) == {"Accept", "Decline"} and not bid["canCounter"]
        assert bid["offer"] == 8 and bid["locked"] == 1
        return {"action": "Accept", "params": {"quantity": 1},
                "reason": "8金报价已锁定，高于商店收购价，足够购买面包。"}
    assert set(actions) == {"Accept", "Decline", "CounterOffer"} and bid["canCounter"]
    ask = {6: 10, 7: 8}[bid["offer"]]
    return {"action": "CounterOffer", "params": {"quantity": 1, "ask": ask},
            "reason": f"目前报价{bid['offer']}金，仍允许还价，希望以{ask}金卖出。"}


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
            answer = decide(json.loads(self.rfile.read(size)), self.server.recovery)
        except (AssertionError, KeyError, ValueError, TypeError, IndexError) as error:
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


def create_fixture(recovery=False):
    server = HTTPServer(("127.0.0.1", 17894), Fixture)
    server.recovery = recovery
    return server


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--recovery", action="store_true", help="use with -TownAgentRecoveryQA")
    with create_fixture(parser.parse_args().recovery) as fixture:
        fixture.serve_forever()
