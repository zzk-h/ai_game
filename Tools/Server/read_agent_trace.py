"""Correlate one development server's decision, transport and optional prompt records."""
import argparse
import json
from pathlib import Path
import re
import sys

MARKER = "[AgentDecision] "
PROMPT = re.compile(r"\[AgentPrompt\] ticket=(\d+) source=(Loopback|DeepSeek) file=([0-9A-Fa-f]{32}\.json)$")
USAGE = re.compile(r"\[DeepSeek\] ticket=(\d+) source=(Loopback|DeepSeek) immediate=[01] status=(\d+) valid=[01] ms=[\d.]+ tokens=(\d+)$")


def messages(log, filename):
    folder = log.parent / "AgentPrompts"
    path = folder / filename
    if folder.is_symlink() or path.is_symlink() or path.stat().st_size > 512 * 1024:
        raise ValueError("invalid prompt file")
    request = json.loads(path.read_text(encoding="utf-8-sig"))
    system, user = request["messages"]
    if system["role"] != "system" or user["role"] != "user":
        raise ValueError("unexpected message roles")
    # Pretty-print only the approved messages, never other fields from a file.
    context = json.loads(user["content"])
    return ("  system  " + text(system["content"]) + "\n  user  " +
            json.dumps(context, ensure_ascii=False, indent=2))


def text(value):
    """Keep model-provided summaries on a single printable line."""
    return " ".join("".join(ch if ch.isprintable() else " " for ch in str(value)).split())


def describe(row):
    event = row["event"]
    if event == "request":
        env = row.get("environment", {})
        details = [f'{row["model"]} · {row["trigger"]}']
        if "failure" in row:
            failure = row["failure"]
            failed = failure["failedAction"]
            details.append(f'重规划  原计划 #{row["parentPlan"]}「{failure["originalPlan"]["goal"]}」'
                           f'  第 {failed["step"]} 步 {failed["action"]}  {failed["phase"]}  {failed["reason"]}')
        elif row.get("parentPlan"):
            details.append(f'原计划 #{row["parentPlan"]}')
        if "minute" in env:
            day, minute = divmod(int(env["minute"]), 1440)
            details.append(f'第{day + 1}天 {minute // 60:02d}:{minute % 60:02d} {env.get("meal", "")}')
        for key, label in (("coins", "金币"), ("stamina", "体力"), ("wheat", "麦"),
                           ("fish", "鱼"), ("bread", "面包")):
            if key in env:
                details.append(f'{label} {env[key]}')
        if "offer" in env.get("quote", {}):
            details.append(f'报价 {env["quote"]["offer"]} 金')
        if row.get("previousResult"):
            details.append(f'上次反馈「{row["previousResult"]}」')
        return "请求  " + "  ".join(details)
    if event == "rejection":
        return f'拒绝  计划 #{row["planId"]} 第 {row["step"]} 步  {row["phase"]}  {row["result"]}'
    if event == "receipt":
        return f'回执  计划 #{row["planId"]} 第 {row["step"]} 步  {row["result"]}'
    if event == "decision":
        result = f'答复  {row.get("source", "")} {row["status"]}'
        if "serviceMs" in row:
            result += f'  模型 {row["serviceMs"]} ms'
        result += f'  总计 {row["totalMs"]} ms'
        if "summary" in row:
            result += f'  目标「{row["goal"]}」  摘要「{row["summary"]}」'
        actions = [row["answer"]] if "answer" in row else row.get("actions", [])
        if actions:
            result += "  " + " → ".join(
                step["action"] + "(" + ", ".join(f"{k}={v}" for k, v in step["params"].items()) + ")"
                for step in actions
            )
        if "answer" in row:
            result += f'  选择依据「{row["reason"]}」' if row.get("reason") else "  未提供选择依据"
        return result
    raise ValueError("unrecognized event")


def main():
    parser = argparse.ArgumentParser(description="按居民查看开发专服的决策和执行记录")
    parser.add_argument("log", type=Path, help="开启 -TownAgentTrace 后的专服日志")
    parser.add_argument("--agent", help="只显示这个居民，如 resident_002")
    parser.add_argument("--ticket", type=int, help="只显示指定请求编号")
    parser.add_argument("--prompts", action="store_true", help="展开 -TownAgentPrompts 保存的 system 和 user 消息")
    args = parser.parse_args()
    count = errors = 0
    pending = {}
    shown = 0
    with args.log.open(encoding="utf-8-sig", errors="replace") as log:
        for line_number, line in enumerate(log, 1):
            # On a failed test UE prints the same events again with a trailing [log].
            if "LogAutomationController: LogTemp:" in line and line.rstrip().endswith("[log]"):
                continue
            _, found, payload = line.partition(MARKER)
            if not found:
                if " invalidated " in line and "[Agent] " in line and args.ticket is None:
                    detail = line.partition("[Agent] ")[2]
                    if not args.agent or detail.startswith(args.agent + " "):
                        print(text(f"{line_number}  计划失效  {detail}"))
                    continue
                match = PROMPT.search(line) or USAGE.search(line)
                if not match:
                    continue
                ticket = int(match[1])
                if ticket not in pending:
                    continue
                prefix = f"{line_number}  {pending[ticket]}  #{ticket}  {match[2]}"
                if match.re is USAGE:
                    print(text(f"{prefix}  HTTP {match[3]}  {match[4]} tokens"))
                else:
                    print(text(f"{prefix}  请求文件 AgentPrompts/{match[3]}"))
                    if args.prompts:
                        try:
                            print(messages(args.log, match[3]))
                            shown += 1
                        except (OSError, ValueError, TypeError, KeyError):
                            errors += 1
                            print(f"第 {line_number} 行对应的请求文件缺失或损坏", file=sys.stderr)
                continue
            try:
                row = json.loads(payload)
                ticket = row["ticket"]
                if row["event"] in ("request", "decision"):
                    pending.pop(ticket, None)
                if (args.agent and row["agent"] != args.agent) or (args.ticket is not None and ticket != args.ticket):
                    continue
                print(text(f'{line_number}  {row["agent"]}  #{row["ticket"]}  {describe(row)}'))
                if row["event"] == "request":
                    pending[ticket] = row["agent"]
                count += 1
            except (KeyError, AttributeError, TypeError, ValueError):
                errors += 1
                print(f"第 {line_number} 行决策记录损坏或不完整", file=sys.stderr)
    if not count:
        print("没有匹配的记录，请检查居民编号和专服的 -TownAgentTrace 参数。", file=sys.stderr)
    elif args.prompts and not shown:
        print("无可用请求原文。仅同时开启 -TownAgentTrace 和 -TownAgentPrompts 的已提交请求会保存。", file=sys.stderr)
    return 1 if errors or not count else 0


if __name__ == "__main__":
    raise SystemExit(main())
