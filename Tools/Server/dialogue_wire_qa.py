"""S11.1 client loopback, or --recall for six public turns and four private repair calls."""
import argparse
import json
from http.server import BaseHTTPRequestHandler, HTTPServer


def answer(request, index, recall=False, fixture=None):
    assert request["model"] == "deepseek-flash" and request["max_tokens"] == (800 if recall else 480)
    assert not request["stream"] and request["thinking"] == {"type": "disabled"}
    system, user = request["messages"]
    assert system["role"] == "system" and "reply" in system["content"]
    assert user["role"] == "user"
    data = json.loads(user["content"])
    assert data["persona"].startswith("小满")
    if recall and data["decision"] == "memoryRepair.v1":
        assert fixture.pending and "failedChanges" in system["content"] and "basis" in system["content"]
        return repair_answer(data, fixture)
    assert set(data["environment"]) == {"minute", "meal", "fed", "profession", "shopWheatPrice", "shopBreadPrice"}
    if recall:
        assert data["decision"] == "dialogueMemory.v1"
        assert "未找到不能证明从未说过" not in system["content"]
        assert all(op in system["content"] for op in ("olderTurns", "remember", "revise", "release", "repeat", "retract"))
        assert fixture.pending is None
        result = recall_answer(data, index)
        if index in (0, 1, 4, 5):
            # Preserve the original operation and its exact authorized sources for comparison.
            if index in (0, 5):
                result["changes"].append(dict(op="remember", key="stamp", kind="other", summary="邮票",
                    sources=[dict(id="turn" if index == 0 else "M1", quote="紫色的蜗牛")],
                    cues=["邮票"], retain="lasting"))
            elif index == 1:
                change = result["changes"][0]
                del change["basis"], change["set"]
                change["summary"] = "阿棠明天交麦子"
            else:
                result["changes"][0]["sources"][0]["quote"] = "风车旁九袋"
            fixture.pending = index, data, result
        return result
    assert data["decision"] == "dialogue"
    assert set(data) == {"decision", "persona", "message", "environment", "conversation"}
    if index == 0:
        assert "白鹭" in data["message"] and data["conversation"] == []
        return "你好呀！桥边的水浅，白鹭常在那儿找小鱼。"
    assert index == 1 and "刚才" in data["message"]
    turn, = data["conversation"]
    assert set(turn) == {"player", "reply", "minute"}
    assert "白鹭" in turn["player"] and "小鱼" in turn["reply"]
    return "记得呀，你说在桥边看见了一只白鹭。"


def repair_answer(data, fixture):
    index, original, result = fixture.pending
    assert set(data) == {"decision", "persona", "minute", "failedChanges", "failures", "memories", "sources"}
    assert data["failedChanges"] == result["changes"] and data["memories"] == original["memories"]
    assert data["persona"] == original["persona"] and data["minute"] == original["environment"]["minute"]
    refs = {"turn": dict(player=original["message"], minute=data["minute"]),
            "thisReply": dict(reply=result["reply"], minute=data["minute"])}
    for row in original["conversation"] + original["olderTurns"]:
        refs[row["id"]] = dict(player=row["player"], minute=row["minute"])
        refs[row["replyId"]] = dict(reply=row["reply"], minute=row["minute"])
    assert data["sources"] == refs
    reasons = " ".join(e["reason"] for e in data["failures"] if e["index"] == 1)
    assert ("quote" if index == 4 else "basis") in reasons
    changes = data["failedChanges"]
    if index == 0:
        changes = []  # Decline. The old utterance is still available for recall at turn six.
    elif index == 1:
        assert "set.when" in reasons
        del changes[0]["summary"]
        changes[0].update(basis="记录约定", set=dict(when="明天傍晚", place="石桥西头", quantity="三袋",
                                                    item="麦子", recipient="阿海"))
    elif index == 4:
        changes[0]["sources"][0]["quote"] = "风车旁，数量改成两袋"
    else:
        assert index == 5  # Return a still-invalid operation. No second repair or loss of the answer.
    fixture.pending = None
    return dict(kind="repair", changes=changes)


def recall_answer(data, index):
    # The last answer must be read from the HTTP body, never supplied from fixture history.
    assert set(data) == {"decision", "persona", "message", "environment", "conversation", "olderTurns", "coverage", "memories"}
    recent, older = data["conversation"], data["olderTurns"]
    assert len(recent) == min(index, 4)
    assert [row["id"] for row in recent] == [f"M{i+1}" for i in range(max(0, index-4), index)]
    assert all(row["replyId"] == "R" + row["id"][1:] for row in recent)
    assert all(row["player"] != data["message"] for row in recent + older)
    assert data["coverage"]["scope"] == "ourTalk" and not data["coverage"]["canLookup"]
    memories = data["memories"]
    assert len(memories) == (0, 0, 1, 2, 1, 1)[index]
    stats = dict(priorTurns=index, evictedTurns=0, retainedTurns=index,
                 omittedRetainedTurns=index-len(recent)-len(older))
    if index:
        stats.update(firstRetainedTurn=1, lastRetainedTurn=index)
    assert data["coverage"]["transcript"] == stats
    assert all(row["turnNumber"] == int(row["id"][1:]) for row in recent + older)
    assert data["coverage"]["memoryStore"] == dict(
        storedItems=len(memories), includedItems=len(memories),
        storedVersions=len(memories) + (index == 5),
        includedVersions=sum(1 + len(m.get("previous", [])) for m in memories))
    changes = []
    if index == 1:
        changes.append(dict(op="remember", kind="intention", key="a", basis="记录约定",
                            sources=[dict(id="turn", quote="明天傍晚，我打算在石桥西头把三袋麦子交给阿海")],
                            set=dict(when="明天傍晚", place="石桥西头", quantity="三袋", item="麦子", recipient="阿海"),
                            cues=["交接", "麦子"], retain="untilEvent"))
    if index == 2:
        assert memories[0]["fields"]["place"] == "石桥西头"
        changes.append(dict(op="remember", key="b", kind="selfReply", summary="面包名",
                            sources=[dict(id="thisReply", quote="饱穗")], cues=["面包"], basis="自己取的名字", retain="brief"))
    if index == 3:
        item, = [m for m in memories if m["kind"] == "selfReply"]
        assert item["excerpts"][0]["reply"] == "饱穗"
        changes.append(dict(op="release", target=item["id"], base=1, basis="不再特意保存"))
    if index == 4:
        assert memories[0]["kind"] == "intention" and memories[0]["version"] == 1
        changes.append(dict(op="revise", target=memories[0]["id"], base=1, key="c", basis="玩家改约",
                            sources=[dict(id="turn", quote="风车旁，数量改成两袋")], set=dict(place="风车旁", quantity="两袋"),
                            cues=["交接", "麦子"], retain="untilEvent"))
    result = dict(kind="answer", changes=changes, used=["turn"])
    if index < 5:
        assert older == [] and data["coverage"]["state"] == "noMatch"
        assert ("邮票" in data["message"]) == (index == 0)
        result["reply"] = ("收到明信片啦？", "阿棠你好。", "我想叫它饱穗。", "我记得。", "地点和数量改了。")[index]
        return result
    assert index == 5 and "邮票" in data["message"] and "蜗牛" not in data["message"]
    assert "蜗牛" not in json.dumps(recent, ensure_ascii=False)
    assert len(older) == 1 and data["coverage"]["state"] == "partial"
    first = older[0]
    assert first["id"] == "M1" and first["replyId"] == "R1" and first["matched"] == "player"
    assert first["reply"] == "收到明信片啦？" and "紫色的蜗牛" in first["player"]
    current = memories[0]
    assert current["version"] == 2 and current["previous"][0]["fields"]["quantity"] == "三袋"
    assert current["fields"] == dict(when="明天傍晚", place="风车旁", quantity="两袋", item="麦子", recipient="阿海")
    result["reply"] = "你之前说过「" + first["player"] + "」。"
    result["used"] = [first["id"], current["id"]]
    return result


class DialogueHandler(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_POST(self):
        if self.path != "/chat/completions" or self.headers.get("Authorization") != "Bearer local-test-only":
            self.send_error(403)
            return
        try:
            size = int(self.headers["Content-Length"])
            assert 0 < size < 65536
            reply = answer(json.loads(self.rfile.read(size)), self.server.turn, self.server.recall, self.server)
        except (ValueError, AssertionError, KeyError, TypeError, IndexError):
            self.send_error(422)
            return
        if self.server.recall and reply["kind"] == "repair":
            self.server.repairs += 1
            print("Validated private memory repair", self.server.repairs, flush=True)
        else:
            self.server.turn += 1
            print("Validated private dialogue turn", self.server.turn, flush=True)
        body = reply if self.server.recall else {"reply": reply}
        message = {"role": "assistant", "content": json.dumps(body, ensure_ascii=False)}
        payload = json.dumps({"choices": [{"finish_reason": "stop", "message": message}]},
                             ensure_ascii=False).encode("utf-8")
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(payload)))
        self.end_headers()
        self.wfile.write(payload)


def create_fixture(recall=False):
    if not __debug__:
        raise RuntimeError("Validation requires Python assertions")
    server = HTTPServer(("127.0.0.1", 17894), DialogueHandler)
    server.turn = 0
    server.repairs = 0
    server.pending = None
    server.recall = recall
    return server


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--recall", action="store_true")
    with create_fixture(parser.parse_args().recall) as server:
        server.serve_forever()
