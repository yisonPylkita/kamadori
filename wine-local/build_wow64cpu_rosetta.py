#!/usr/bin/env python3
import hashlib
import os
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "third_party", "wine", "dlls", "wow64cpu", "cpu.c")
SPEC = os.path.join(ROOT, "third_party", "wine", "dlls", "wow64cpu", "wow64cpu.spec")
BUILD_TREE = os.path.join(ROOT, "build", "wine-12")
OUT_DIR = os.path.join(ROOT, ".local", "wine-12")
WORK_DIR = os.path.join(ROOT, "build", "wine-12", "rosetta-src")
OUTPUT = os.path.join(OUT_DIR, "wow64cpu_rosetta.dll")


def replace_once(text, old, new, label):
    count = text.count(old)
    if count != 1:
        raise SystemExit(f"patch anchor mismatch for {label}: found {count}")
    return text.replace(old, new, 1)


def patched_source():
    with open(SRC, encoding="utf-8") as f:
        text = f.read()
    text = replace_once(
        text,
        '#include "ntstatus.h"\n#include "windef.h"',
        '#include "ntstatus.h"\n#define WIN32_NO_STATUS\n#include "windef.h"',
        "win32_no_status",
    )
    text = replace_once(
        text,
        "struct thunk_opcodes\n{\n    struct thunk_32to64 syscall_thunk;\n    struct thunk_32to64 unix_thunk;\n};\n",
        "struct thunk_32to64_rosetta2_workaround\n{\n"
        "    BYTE  lcall;\n"
        "    BYTE  modrm;\n"
        "    DWORD op;\n"
        "    DWORD addr;\n"
        "    WORD  cs;\n"
        "    BYTE  add;\n"
        "    BYTE  add_modrm;\n"
        "    BYTE  add_op;\n"
        "    BYTE  jmp;\n"
        "    BYTE  jmp_modrm;\n"
        "    DWORD jmp_op;\n"
        "    ULONG64 jmp_addr;\n"
        "};\n"
        "struct thunk_opcodes\n{\n"
        "    union\n"
        "    {\n"
        "        struct thunk_32to64 syscall_thunk;\n"
        "        struct thunk_32to64_rosetta2_workaround syscall_thunk_rosetta;\n"
        "    };\n"
        "    union\n"
        "    {\n"
        "        struct thunk_32to64 unix_thunk;\n"
        "        struct thunk_32to64_rosetta2_workaround unix_thunk_rosetta;\n"
        "    };\n"
        "};\n",
        "thunk_structs",
    )
    text = replace_once(
        text,
        "void **__wine_unix_call_dispatcher = NULL;\n",
        "void **__wine_unix_call_dispatcher = NULL;\n\n"
        "BOOL use_rosetta2_workaround;\n\n"
        "static BOOL is_rosetta2(void)\n"
        "{\n"
        "    char buffer[64];\n"
        "    NTSTATUS status = NtQuerySystemInformation( SystemProcessorBrandString, buffer, sizeof(buffer), NULL );\n\n"
        "    if (status || !strstr( buffer, \"VirtualApple\" ))\n"
        "        return FALSE;\n\n"
        "    return TRUE;\n"
        "}\n",
        "is_rosetta2",
    )
    text = replace_once(
        text,
        '                   "movl %edx,4(%rsp)\\n\\t"\n'
        '                   "movl 0xc4(%r13),%r14d\\n\\t"  /* context->Esp */\n'
        '                   "xchgq %r14,%rsp\\n\\t"\n'
        '                   "ljmp *(%r14)\\n"\n'
        '                   ".Lsyscall_32to64_return:\\n\\t"\n',
        '                   "movl %edx,4(%rsp)\\n\\t"\n'
        '                   "movl 0xc4(%r13),%r14d\\n\\t"  /* context->Esp */\n'
        '                   "xchgq %r14,%rsp\\n\\t"\n'
        '                   "cmpl $0, " __ASM_NAME("use_rosetta2_workaround") "\\n\\t"\n'
        '                   "jne syscall_32to64_rosetta2_workaround\\n\\t"\n'
        '                   "ljmp *(%r14)\\n\\t"\n'
        '                   "syscall_32to64_rosetta2_workaround:\\n\\t"\n'
        '                   "subq $0x10,%rsp\\n\\t"\n'
        '                   "movl 4(%r14),%edx\\n\\t"\n'
        '                   "movq %rdx,0x8(%rsp)\\n\\t"\n'
        '                   "movl 0(%r14),%edx\\n\\t"\n'
        '                   "movq %rdx,(%rsp)\\n\\t"\n'
        '                   "lretq\\n"\n'
        '                   ".Lsyscall_32to64_return:\\n\\t"\n',
        "syscall_return",
    )
    text = replace_once(
        text,
        '                   "movl %edx,4(%rsp)\\n\\t"\n'
        '                   "movl 0xc4(%r13),%r14d\\n\\t"  /* context->Esp */\n'
        '                   "xchgq %r14,%rsp\\n\\t"\n'
        '                   "ljmp *(%r14)" )\n',
        '                   "movl %edx,4(%rsp)\\n\\t"\n'
        '                   "movl 0xc4(%r13),%r14d\\n\\t"  /* context->Esp */\n'
        '                   "xchgq %r14,%rsp\\n\\t"\n'
        '                   "cmpl $0, " __ASM_NAME("use_rosetta2_workaround") "\\n\\t"\n'
        '                   "jne unix_call_32to64_rosetta2_workaround\\n\\t"\n'
        '                   "ljmp *(%r14)\\n\\t"\n'
        '                   "unix_call_32to64_rosetta2_workaround:\\n\\t"\n'
        '                   "subq $0x10,%rsp\\n\\t"\n'
        '                   "movl 4(%r14),%edx\\n\\t"\n'
        '                   "movq %rdx,0x8(%rsp)\\n\\t"\n'
        '                   "movl 0(%r14),%edx\\n\\t"\n'
        '                   "movq %rdx,(%rsp)\\n\\t"\n'
        '                   "lretq" )\n',
        "unix_return",
    )
    text = replace_once(
        text,
        "    wow64info->CpuFlags |= WOW64_CPUFLAGS_MSFT64;\n\n    LdrGetDllHandle(",
        "    wow64info->CpuFlags |= WOW64_CPUFLAGS_MSFT64;\n\n    use_rosetta2_workaround = is_rosetta2();\n\n    LdrGetDllHandle(",
        "process_init_flag",
    )
    old_init = (
        "    thunk->syscall_thunk.ljmp  = 0xff;\n"
        "    thunk->syscall_thunk.modrm = 0x2d;\n"
        "    thunk->syscall_thunk.op    = PtrToUlong( &thunk->syscall_thunk.addr );\n"
        "    thunk->syscall_thunk.addr  = PtrToUlong( syscall_32to64 );\n"
        "    thunk->syscall_thunk.cs    = cs64_sel;\n\n"
        "    thunk->unix_thunk.ljmp  = 0xff;\n"
        "    thunk->unix_thunk.modrm = 0x2d;\n"
        "    thunk->unix_thunk.op    = PtrToUlong( &thunk->unix_thunk.addr );\n"
        "    thunk->unix_thunk.addr  = PtrToUlong( unix_call_32to64 );\n"
        "    thunk->unix_thunk.cs    = cs64_sel;\n"
    )
    new_init = (
        "    if (use_rosetta2_workaround)\n"
        "    {\n"
        "        thunk->syscall_thunk_rosetta.lcall     = 0xff;\n"
        "        thunk->syscall_thunk_rosetta.modrm     = 0x1d;\n"
        "        thunk->syscall_thunk_rosetta.op        = PtrToUlong( &thunk->syscall_thunk_rosetta.addr );\n"
        "        thunk->syscall_thunk_rosetta.addr      = PtrToUlong( &thunk->syscall_thunk_rosetta.add );\n"
        "        thunk->syscall_thunk_rosetta.cs        = cs64_sel;\n"
        "        thunk->syscall_thunk_rosetta.add       = 0x83;\n"
        "        thunk->syscall_thunk_rosetta.add_modrm = 0xc4;\n"
        "        thunk->syscall_thunk_rosetta.add_op    = 0x08;\n"
        "        thunk->syscall_thunk_rosetta.jmp       = 0xff;\n"
        "        thunk->syscall_thunk_rosetta.jmp_modrm = 0x25;\n"
        "        thunk->syscall_thunk_rosetta.jmp_op    = 0x00;\n"
        "        thunk->syscall_thunk_rosetta.jmp_addr  = PtrToUlong( syscall_32to64 );\n"
        "    }\n"
        "    else\n"
        "    {\n"
        "        thunk->syscall_thunk.ljmp  = 0xff;\n"
        "        thunk->syscall_thunk.modrm = 0x2d;\n"
        "        thunk->syscall_thunk.op    = PtrToUlong( &thunk->syscall_thunk.addr );\n"
        "        thunk->syscall_thunk.addr  = PtrToUlong( syscall_32to64 );\n"
        "        thunk->syscall_thunk.cs    = cs64_sel;\n"
        "    }\n\n"
        "    if (use_rosetta2_workaround)\n"
        "    {\n"
        "        thunk->unix_thunk_rosetta.lcall     = 0xff;\n"
        "        thunk->unix_thunk_rosetta.modrm     = 0x1d;\n"
        "        thunk->unix_thunk_rosetta.op        = PtrToUlong( &thunk->unix_thunk_rosetta.addr );\n"
        "        thunk->unix_thunk_rosetta.addr      = PtrToUlong( &thunk->unix_thunk_rosetta.add );\n"
        "        thunk->unix_thunk_rosetta.cs        = cs64_sel;\n"
        "        thunk->unix_thunk_rosetta.add       = 0x83;\n"
        "        thunk->unix_thunk_rosetta.add_modrm = 0xc4;\n"
        "        thunk->unix_thunk_rosetta.add_op    = 0x08;\n"
        "        thunk->unix_thunk_rosetta.jmp       = 0xff;\n"
        "        thunk->unix_thunk_rosetta.jmp_modrm = 0x25;\n"
        "        thunk->unix_thunk_rosetta.jmp_op    = 0x00;\n"
        "        thunk->unix_thunk_rosetta.jmp_addr  = PtrToUlong( unix_call_32to64 );\n"
        "    }\n"
        "    else\n"
        "    {\n"
        "        thunk->unix_thunk.ljmp  = 0xff;\n"
        "        thunk->unix_thunk.modrm = 0x2d;\n"
        "        thunk->unix_thunk.op    = PtrToUlong( &thunk->unix_thunk.addr );\n"
        "        thunk->unix_thunk.addr  = PtrToUlong( unix_call_32to64 );\n"
        "        thunk->unix_thunk.cs    = cs64_sel;\n"
        "    }\n"
    )
    text = replace_once(text, old_init, new_init, "thunk_init")
    return text


def build():
    if not os.path.isfile(SRC):
        raise SystemExit(f"Wine source not found: {SRC}")
    os.makedirs(WORK_DIR, exist_ok=True)
    os.makedirs(OUT_DIR, exist_ok=True)
    src_out = os.path.join(WORK_DIR, "cpu.c")
    obj_out = os.path.join(WORK_DIR, "cpu.o")
    with open(src_out, "w", encoding="utf-8") as f:
        f.write(patched_source())
    wine_inc = os.path.join(ROOT, "third_party", "wine", "include")
    build_inc = os.path.join(BUILD_TREE, "include")
    cc_cmd = [
        "x86_64-w64-mingw32-gcc", "-c", "-o", obj_out, src_out,
        "-I" + os.path.join(ROOT, "third_party", "wine", "dlls", "wow64cpu"),
        "-I" + build_inc, "-I" + wine_inc, "-I" + os.path.join(wine_inc, "msvcrt"),
        "-D_MSVCR_VER=0", "-D__WINESRC__", "-D__WINE_PE_BUILD", "-O2",
        "-fno-strict-aliasing", "-ffunction-sections", "-mlong-double-64",
        "-mcx16", "-mcmodel=small", "-Wall",
    ]
    subprocess.run(cc_cmd, check=True)
    link_cmd = [
        os.path.join(BUILD_TREE, "tools", "winegcc", "winegcc"),
        "-o", OUTPUT, "--wine-objdir", BUILD_TREE, "--cc-cmd=x86_64-w64-mingw32-gcc",
        "-b", "x86_64-w64-mingw32", "-shared", SPEC,
        "-nodefaultlibs", "-Wl,--image-base,0x10000000", obj_out,
        os.path.join(BUILD_TREE, "dlls", "wow64", "x86_64-windows", "libwow64.a"),
        os.path.join(BUILD_TREE, "dlls", "ntdll", "x86_64-windows", "libntdll.a"),
        os.path.join(BUILD_TREE, "libs", "winecrt0", "x86_64-windows", "libwinecrt0.a"),
        os.path.join(BUILD_TREE, "libs", "compiler-rt", "x86_64-windows", "libcompiler-rt.a"),
        "-Wl,--build-id",
    ]
    subprocess.run(link_cmd, check=True, cwd=BUILD_TREE)
    h = hashlib.sha256(open(OUTPUT, "rb").read()).hexdigest()
    print(f"built {OUTPUT} sha256={h}")
    return OUTPUT, h


if __name__ == "__main__":
    build()
