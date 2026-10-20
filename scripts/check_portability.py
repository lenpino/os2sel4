"""Checker of the static portability rule (Spec S6b, R0; Spec SP, R1; D-145,
D-183, D-184). scripts/check-portability.sh runs it in the container.

Usage: python3 -I scripts/check_portability.py check|list EXCEPTIONS
  Reads on its standard input the NUL-separated list of files to check,
  relative to the current directory (the repository root).
  check  exits with 1 if a file outside the zones of D-143 breaks the rule and
         is not in EXCEPTIONS, if an exception is malformed or has no
         findings, or if it is not a listed file.
  list   prints every file outside the zones that breaks the rule, ignoring
         EXCEPTIONS, and exits with 0.

What breaks the rule outside the zones (comments and literals do not count):
  - D-145: identifiers with seL4_X86_, VMX or EPT, and <sel4/arch/...>
    headers;
  - D-183: CONFIG_VTX, CONFIG_X86*, CONFIG_ARCH_*, __x86_64__, __i386__,
    __aarch64__ and seL4_UserContext, also inside preprocessor conditionals;
    the asm and __asm__ keywords in C files; and any .S or .s file.

EXCEPTIONS: one line per file, «path  # D-nnn», where D-nnn is the decision
that allows it. Lines starting with # are comments.
"""

import re
import sys

# Zones of D-143: monitor/ and guest/ (OS/2 execution layer) and any arch/
# directory. kernel/, out/ and docs/ are not scanned.
ZONE_ROOTS = ("monitor", "guest", "kernel", "out", "docs")

# Comments, string and character literals; replaced by a space so that the
# tokens on both sides stay apart.
STRIP = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'', re.S)
INCLUDE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]', re.M)
IDENT = re.compile(r'[A-Za-z_][A-Za-z0-9_]*')
# Words inside an identifier: split at underscores and at case changes, so
# that ROOT_DEPTH does not match EPT and seL4_TCB_SetEPTRoot does.
WORD = re.compile(r'[A-Z]+(?=[A-Z][a-z])|[A-Z]*[a-z0-9]+|[A-Z]+|[0-9]+')
# D-183: architecture macros and the register context of seL4.
ARCH_IDENT = re.compile(r'CONFIG_VTX|CONFIG_X86\w*|CONFIG_ARCH_\w*|__x86_64__|__i386__|__aarch64__|seL4_UserContext')
ASM_KEYWORDS = ("asm", "__asm__")
C_SUFFIXES = (".c", ".h")
ASM_SUFFIXES = (".S", ".s")
EXCEPTION_LINE = re.compile(r'^(\S+)\s+#\s*(D-\d+)\b')


def in_zone(path):
    parts = path.split("/")
    if parts[0] in ZONE_ROOTS:
        return True
    return "arch" in parts[:-1]


def bad_ident(name):
    if "seL4_X86_" in name or ARCH_IDENT.fullmatch(name):
        return True
    for part in name.split("_"):
        for w in WORD.findall(part):
            if re.match(r'(EPT|VMX|vmx|ept)', w):
                # A caps run starting with EPT or VMX (EPTPD), or a word
                # equal to ept or starting with vmx (ept_pd, vmx_entry).
                if w.isupper() or w.startswith("vmx") or w == "ept":
                    return True
    return False


def findings(path, text):
    """Sorted list of what breaks the rule in the file path with contents text."""
    found = set()
    if path.endswith(ASM_SUFFIXES):
        found.add("archivo " + path.rsplit(".", 1)[1])
    # In #include, a string literal is the header name: it is kept.
    kept = STRIP.sub(lambda m: m.group(0) if m.group(0).startswith('"') else " ", text)
    for inc in INCLUDE.findall(kept):
        if inc.startswith("sel4/arch/"):
            found.add("<" + inc + ">")
    for name in IDENT.findall(STRIP.sub(" ", text)):
        if bad_ident(name):
            found.add(name)
        elif name in ASM_KEYWORDS and path.endswith(C_SUFFIXES):
            found.add(name)
    return sorted(found)


def read_exceptions(path):
    """Returns (exceptions, errors): the listed paths and the malformed lines."""
    exceptions, errors = [], []
    with open(path, encoding="utf-8") as f:
        for n, line in enumerate(f, 1):
            line = line.strip()
            if not line or line.startswith("#"):
                continue
            m = EXCEPTION_LINE.match(line)
            if m is None:
                errors.append(f"portabilidad: línea {n} de la lista de excepciones sin decisión («ruta  # D-nnn»): {line}")
            else:
                exceptions.append(m.group(1))
    return exceptions, errors


def main(argv, stdin):
    mode, exceptions_path = argv[1], argv[2]
    paths = [p for p in stdin.read().split("\0") if p]

    hits = {}
    for path in paths:
        if in_zone(path):
            continue
        with open(path, encoding="utf-8", errors="replace") as f:
            found = findings(path, f.read())
        if found:
            hits[path] = found

    if mode == "list":
        for path in sorted(hits):
            print(f"{path}: {' '.join(hits[path][:6])}{' ...' if len(hits[path]) > 6 else ''}")
        return 0

    exceptions, errors = read_exceptions(exceptions_path)
    status = 1 if errors else 0
    for e in errors:
        print(e)
    for exc in exceptions:
        if exc not in paths:
            print(f"portabilidad: la excepción {exc} no es un archivo versionado")
            status = 1
        elif exc not in hits:
            print(f"portabilidad: la excepción {exc} no tiene apariciones que la regla detecte")
            status = 1
    for path in sorted(hits):
        if path not in exceptions:
            print(f"portabilidad: {path} usa {' '.join(hits[path])} fuera de las zonas de D-143")
            status = 1
    if status == 0:
        print(f"portabilidad: sin apariciones fuera de las zonas de D-143 ({len(exceptions)} excepciones)")
    return status


if __name__ == "__main__":
    sys.exit(main(sys.argv, sys.stdin))
