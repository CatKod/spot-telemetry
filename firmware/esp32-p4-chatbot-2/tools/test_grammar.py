"""Exercise the firmware grammar on the host, against the real schema.

The grammar is a byte-at-a-time acceptor, so a mistake shows up as "the model
suddenly emits nothing" rather than an error - the sampler is simply never
offered the token. That is expensive to debug over UART.

This compiles `nd_grammar.c` into a host binary with a tiny driver and checks
the cases that matter:

    accept   a valid call for every tool, including free text
  reject   a missing required field
  reject   a tool that is no longer in the schema

It reuses the shipped C rather than reimplementing the rules in Python, which is
the only version that proves anything about the board.
"""
from __future__ import annotations

import json
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GRAMMAR_C = os.path.join(HERE, "components", "needle", "src", "nd_grammar.c")
INCLUDE = os.path.join(HERE, "components", "needle", "include")
SCHEMA = r"D:\GitHub\cactus\training\smart-parking\data\tools\parking_tools.json"

DRIVER = r"""
#include <stdio.h>
#include <string.h>
#include "nd_grammar.h"
#include "schema.h"

static nd_grammar g;

/* Feed the whole string through the acceptor, one byte at a time. */
static int feed(const char *s)
{
    nd_gstate st;
    nd_gstate_init(&st, &g);
    nd_gstate_open(&st);
    for (const char *p = s; *p; p++) {
        if (!nd_gstate_byte(&st, *p))
            return 0;
    }
    return 1;
}

static int expect(const char *what, const char *s, int want)
{
    int got = feed(s);
    printf("%-58s %s\n", what, got == want ? "ok" : (got ? "ACCEPTED" : "REJECTED"));
    return got == want;
}

int main(void)
{
    const char *err = NULL;
    int bad = 0;

    if (nd_grammar_compile(&g, TOOLS, strlen(TOOLS), &err) != 0) {
        printf("compile FAILED: %s\n", err ? err : "?");
        return 2;
    }
    printf("compiled %u tools\n", g.n_tools);
    for (unsigned i = 0; i < g.n_tools; i++) {
        printf("  %-18s %u props", g.tools[i].name, g.tools[i].n_props);
        for (unsigned k = 0; k < g.tools[i].n_props; k++) {
            const nd_prop *pr = &g.tools[i].props[k];
            printf("  %s(type=%u,enum=%u,quoted=%u)", pr->name, pr->type,
                   pr->n_enum, pr->enum_quoted);
        }
        printf("\n");
    }

    bad += !expect("count_free_slots, empty args",
        "[{\"name\":\"count_free_slots\",\"arguments\":{}}]", 1);
    bad += !expect("find_car by plate",
        "[{\"name\":\"find_car\",\"arguments\":{\"plate\":\"30H30347\"}}]", 1);
    bad += !expect("find_car by card=3012",
        "[{\"name\":\"find_car\",\"arguments\":{\"card\":3012}}]", 1);
    bad += !expect("find_car card=30 is below minimum 1000",
        "[{\"name\":\"find_car\",\"arguments\":{\"card\":30}}]", 0);
    bad += !expect("find_car both plate and card",
        "[{\"name\":\"find_car\",\"arguments\":{\"plate\":\"30H30347\",\"card\":3012}}]", 1);

    /* `chat_reply` là tool của schema v3. `kind` là enum ĐÓNG: giá trị ngoài
     * tập không được sinh ra. Bốn giá trị dưới là toàn bộ tập hợp lệ.
     *
     * Bản v2 dùng `reply(text)` với chuỗi tự do, và đo được 0/24: model 45M
     * không sinh nổi câu tiếng Anh. Enum chuyển việc sinh chữ sang firmware. */
    bad += !expect("chat_reply kind=greet",
        "[{\"name\":\"chat_reply\",\"arguments\":{\"kind\":\"greet\"}}]", 1);
    bad += !expect("chat_reply kind=thanks",
        "[{\"name\":\"chat_reply\",\"arguments\":{\"kind\":\"thanks\"}}]", 1);
    bad += !expect("chat_reply kind outside the enum",
        "[{\"name\":\"chat_reply\",\"arguments\":{\"kind\":\"weather\"}}]", 0);
    bad += !expect("chat_reply without kind (required)",
        "[{\"name\":\"chat_reply\",\"arguments\":{}}]", 0);

    /* Tool đã bỏ phải bị TỪ CHỐI ở mức grammar, không chỉ ở mức dispatch:
     * model không được phép sinh ra chúng ngay từ đầu. `reply` vào danh sách
     * này ở v3 vì free-text đã bị thay bằng enum. */
    bad += !expect("reply(text) is no longer in the schema",
        "[{\"name\":\"reply\",\"arguments\":{\"text\":\"Hello.\"}}]", 0);

    /* Tool đã bỏ phải bị TỪ CHỐI ở mức grammar, không chỉ ở mức dispatch:
     * model không được phép sinh ra chúng ngay từ đầu. */
    bad += !expect("gate_barrier is no longer in the schema",
        "[{\"name\":\"gate_barrier\",\"arguments\":{\"action\":\"open\"}}]", 0);
    bad += !expect("slot_light is no longer in the schema",
        "[{\"name\":\"slot_light\",\"arguments\":{\"slot\":3,\"color\":\"green\"}}]", 0);

    printf("\n%s\n", bad ? "FAILURES" : "all grammar cases pass");
    return bad ? 1 : 0;
}
"""


def find_cc() -> str:
    """A host compiler. The RISC-V cross compiler builds a RISC-V binary that
    Windows cannot run ("not compatible with the version of Windows"), so only
    native toolchains are candidates."""
    candidates = [
        r"C:\msys64\usr\bin\gcc.exe",
        r"C:\msys64\mingw64\bin\gcc.exe",
        "gcc",
    ]
    for path in candidates:
        if path == "gcc" or os.path.exists(path):
            return path
    raise SystemExit("no host C compiler found (looked for msys64 gcc)")


def main() -> int:
    with open(SCHEMA, encoding="utf-8") as handle:
        schema = json.dumps(json.load(handle), separators=(",", ":"), ensure_ascii=False)

    with tempfile.TemporaryDirectory() as tmp:
        driver = os.path.join(tmp, "driver.c")
        with open(driver, "w", encoding="utf-8") as handle:
            handle.write(DRIVER)

        exe = os.path.join(tmp, "grammar_test.exe")
        cc = find_cc()
        # Write the schema to a file and include it, instead of passing it as a
        # -D string: the msys gcc is invoked directly (no shell), so a schema
        # full of quotes and backslashes is not survivable on the command line.
        schema_h = os.path.join(tmp, "schema.h")
        with open(schema_h, "w", encoding="utf-8") as handle:
            escaped = schema.replace("\\", "\\\\").replace('"', '\\"')
            handle.write(f'static const char TOOLS[] = "{escaped}";\n')

        cmd = [cc, "-O1", "-o", exe,
               "-I", INCLUDE, "-I", tmp, driver, GRAMMAR_C]
        print(f"cc: {cc}")
        build = subprocess.run(cmd, capture_output=True, text=True)
        if build.returncode != 0:
            # gcc prints "gcc: fatal error: no input files" when it cannot see
            # an argument it expected; show the full command to make that obvious
            print("command:", " ".join(cmd))
            print("compile failed:")
            print(build.stderr[-3000:])
            return 1

        run = subprocess.run([exe], capture_output=True, text=True)
        print(run.stdout)
        if run.stderr:
            print(run.stderr[-2000:])
        return run.returncode


if __name__ == "__main__":
    sys.exit(main())
