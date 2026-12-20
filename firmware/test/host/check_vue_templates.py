#!/usr/bin/env python3
"""App 页面模板标签配平检查。

为什么需要：
    uni-app 的 <template> **必须只有一个根元素**。多一个 </view> 或少一个 </view>，
    就会报 "Component template should contain exactly one root element"，
    而且报错行号指向最后一行，很难一眼看出是哪个标签多了 —— 编译直接失败。

    这个脚本把每个 .vue 的 template 段按标签栈走一遍：
      · 遇到 </x> 但栈空 -> 多余闭合
      · 遇到 </x> 与栈顶不符 -> 标签交叉
      · 结束仍有残留 -> 未闭合
    并额外检查根元素是否唯一。

用法（在仓库根执行）：
    python3 firmware/test/host/check_vue_templates.py
"""
import os
import re
import sys

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))

# 自闭合/空元素（Vue 里这些没有结束标签）
VOID = {
    "image", "input", "slider", "switch", "progress", "canvas", "video",
    "audio", "textarea", "picker", "checkbox", "radio", "navigator", "br", "hr",
}

TAG_RE = re.compile(r"<(/?)([a-zA-Z][\w-]*)([^>]*?)(/?)>")
TEMPLATE_RE = re.compile(r"<template>(.*?)</template>", re.S)


def check_template(path, tpl):
    """返回问题列表。"""
    problems = []
    stack = []
    roots = 0
    depth_zero_start = False
    for m in TAG_RE.finditer(tpl):
        closing, tag, attrs, selfclose = m.group(1), m.group(2), m.group(3), m.group(4)
        if tag in VOID or selfclose == "/":
            if not stack:
                roots += 1
            continue
        if closing:
            if not stack:
                problems.append("多余的 </%s>" % tag)
                continue
            top = stack.pop()
            if top != tag:
                problems.append("标签交叉：</%s> 对应的是 <%s>" % (tag, top))
        else:
            if not stack:
                roots += 1
            stack.append(tag)
    if stack:
        problems.append("未闭合：%s" % " ".join(stack))
    if roots > 1:
        problems.append("根元素有 %d 个（Vue 模板只能有一个根元素）" % roots)
    return problems


def main():
    app_dir = os.path.join(REPO, "app")
    files = []
    pages = os.path.join(app_dir, "pages")
    if os.path.isdir(pages):
        for root, _dirs, names in os.walk(pages):
            for n in sorted(names):
                if n.endswith(".vue"):
                    files.append(os.path.join(root, n))

    if not files:
        print("没找到 .vue 页面文件（路径 %s 不存在？）" % pages)
        return 1

    bad = 0
    for p in files:
        with open(p, encoding="utf-8") as f:
            s = f.read()
        m = TEMPLATE_RE.search(s)
        if not m:
            continue
        problems = check_template(p, m.group(1))
        rel = os.path.relpath(p, REPO)
        if problems:
            bad += 1
            for pr in problems:
                print("FAIL %s -- %s" % (rel, pr))
        else:
            print("ok   %s" % rel)

    print("")
    if bad:
        print("%d 个文件模板有问题" % bad)
        return 1
    print("全部通过：%d 个页面模板标签配平且根元素唯一" % len(files))
    return 0


if __name__ == "__main__":
    sys.exit(main())
