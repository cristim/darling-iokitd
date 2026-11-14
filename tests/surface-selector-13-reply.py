#!/usr/bin/env python3
"""Host test for IOSurfaceRoot's selector 13 reply in src/IOSurfaceRoot.mm.

A guest client cannot tell a reply word iokitd wrote as 0 from one it never wrote (the server's output buffer is not
poisoned), so this cuts the reply array and answerSelector13 out of the source, builds them against a 0xAA-filled
buffer and checks that all 40 bytes are the words the real Mac returned (written out here independently), that
*outputCount is 40 and that nothing past byte 40 is touched.

Usage: CXX=clang++ python3 tests/surface-selector-13-reply.py [source dir]
The optional source dir defaults to this checkout's src/.
"""
import os, re, subprocess, sys, tempfile

here = os.path.dirname(os.path.abspath(__file__))
src = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, "..", "src")
text = open(os.path.join(src, "IOSurfaceRoot.mm")).read()

arr = re.search(r"^static const uint32_t selector13Reply\[10\] = \{[^}]*\};$", text, re.M)
fn = re.search(r"^IOReturn IOSurfaceRoot::answerSelector13\(.*?\n\}\n", text, re.M | re.S)
if not arr or not fn:
    sys.exit("selector13Reply or IOSurfaceRoot::answerSelector13 not found")

program = r'''
#include <cstdint>
#include <cstring>
#include <cstdio>
typedef int IOReturn; typedef unsigned long long IOByteCount; typedef unsigned UInt32;
#define kIOReturnSuccess 0
struct IOSurfaceRoot { IOReturn answerSelector13(void*, IOByteCount*); };
ARRAY
FUNC
int main() {
	static const uint32_t want[10] = {16383, 127, 32768, 0, 16384, 0, 16384, 0, 65536, 0};
	unsigned char out[64];
	memset(out, 0xAA, sizeof(out));
	IOByteCount n = 40;
	IOSurfaceRoot r;
	if (r.answerSelector13(out, &n) != kIOReturnSuccess) { puts("FAIL: not success"); return 1; }
	if (n != 40) { printf("FAIL: outputCount %llu\n", n); return 1; }
	if (memcmp(out, want, 40) != 0) { puts("FAIL: the 40 reply bytes differ from the real service's"); return 1; }
	for (int i = 40; i < 64; i++) if (out[i] != 0xAA) { puts("FAIL: wrote past 40 bytes"); return 1; }
	puts("PASS: selector 13 reply is the 40 bytes the real service gave, nothing more");
	return 0;
}
'''.replace("ARRAY", arr.group(0)).replace("FUNC", fn.group(0))

with tempfile.TemporaryDirectory() as d:
    cpp, exe = os.path.join(d, "t.cpp"), os.path.join(d, "t")
    open(cpp, "w").write(program)
    subprocess.check_call([os.environ.get("CXX", "clang++"), "-std=c++17", "-Wall", "-o", exe, cpp])
    sys.exit(subprocess.call([exe]))
