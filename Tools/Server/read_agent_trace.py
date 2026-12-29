"""Read only the [AgentDecision] JSON rows in one development server log."""
import argparse
import json
from pathlib import Path
import sys

MARKER = "[AgentDecision] "


def text(value):
    """Keep model-provided summaries on a single printable line."""
    return " ".join("".join(ch if ch.isprintable() else " " for ch in str(value)).split())


def describe(row):
    event = row["event"]
    if event == "request":
        env = row.get("environment", {})
        details = [f'{row["model"]} · {row["trigger"]}']
        if row.get("parentPlan"):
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
        return "请求  " + "  ".join(details)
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
        return result
    raise ValueError("unrecognized event")


def main():
    parser = argparse.ArgumentParser(description="按居民查看开发专服的决策和执行记录")
    parser.add_argument("log", type=Path, help="开启 -TownAgentTrace 后的专服日志")
    parser.add_argument("--agent", help="只显示这个居民，如 resident_002")
    args = parser.parse_args()
    count = errors = 0
    with args.log.open(encoding="utf-8-sig", errors="replace") as log:
        for line_number, line in enumerate(log, 1):
            _, found, payload = line.partition(MARKER)
            if not found:
                continue
            try:
                row = json.loads(payload)
                if args.agent and row["agent"] != args.agent:
                    continue
                print(text(f'{line_number}  {row["agent"]}  #{row["ticket"]}  {describe(row)}'))
                count += 1
            except (KeyError, AttributeError, TypeError, ValueError):
                errors += 1
                print(f"第 {line_number} 行决策记录损坏或不完整", file=sys.stderr)
    if not count:
        print("没有匹配的记录，请检查居民编号和专服的 -TownAgentTrace 参数。", file=sys.stderr)
    return 1 if errors or not count else 0


if __name__ == "__main__":
    raise SystemExit(main())
