"""Architecture rules of N1 (Spec SQ, R4; D-230, D-232).

Usage: python3 -I scripts/check_arquitectura.py check|list [RULES [DETAIL [ROOT]]]
  check  exits with 1 if a finding is not covered by an exception of RULES, if
         an exception covers no finding (the lists can only shrink), or if the
         rules file is malformed. Prints one line; the detail of every finding
         goes to DETAIL.
  list   prints every finding, ignoring the exceptions, and exits with 0.

RULES defaults to docs/reglas-arquitectura.toml, which documents the kinds of
rule. ROOT defaults to the repository root; the tests point it to a copy.
The checker only reads text: CMakeLists.txt files and C sources. It runs
without building anything.
"""

import os
import re
import sys
import tomllib
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
SOURCE_SUFFIXES = (".c", ".h", ".S")
KINDS = ("layer", "link", "symbols", "idl", "server_headers", "functions")
CMAKE_COMMAND = re.compile(r"(\w+)\s*\(([^()]*(?:\([^()]*\)[^()]*)*)\)", re.S)
LEXICAL = re.compile(r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'', re.S)
INCLUDE = re.compile(r'^\s*#\s*include\s*([<"])([^>"\n]+)[>"]', re.M)
FUNCTION_HEAD = re.compile(r"(\w+)\s*\([^;{}()]*(?:\([^()]*\)[^;{}()]*)*\)\s*\{")
CMAKE_KEYWORDS = {"PUBLIC", "PRIVATE", "INTERFACE", "STATIC", "SHARED", "OBJECT", "BEFORE", "SYSTEM", "SERVER"}


def strip_lexical(text):
    """Source text without comments and string/character literals; keeps the line breaks.

    The #include lines are read from the original text, so a string here is never a header name."""
    def blank(m):
        s = m.group(0)
        return "\n" * s.count("\n") if s.startswith(("/*", "//")) else s[0] * 2
    return LEXICAL.sub(blank, text)


class Repo:
    """The files of a tree and its CMake model: targets, link edges and include directories."""

    def __init__(self, root, exclude):
        self.root = Path(root)
        self.exclude = tuple(exclude)
        self.files = sorted(self.walk())
        self.targets = {}
        for f in self.files:
            if f.endswith("CMakeLists.txt"):
                self.parse_cmake(f)

    def walk(self):
        for d, dirs, names in os.walk(self.root):
            rel = os.path.relpath(d, self.root)
            dirs[:] = [x for x in dirs if os.path.normpath(os.path.join(rel, x)) not in self.exclude]
            for n in names:
                yield os.path.normpath(os.path.join(rel, n))

    def read(self, rel):
        return (self.root / rel).read_text(encoding="utf-8", errors="replace")

    def expand(self, arg, cmake_dir):
        """A CMake path argument as a path relative to the root, or None if it has an unknown variable."""
        arg = arg.strip('"').replace("${CMAKE_CURRENT_SOURCE_DIR}", cmake_dir).replace("${CMAKE_SOURCE_DIR}", ".")
        if "${" in arg or arg.startswith("$<"):
            return None
        if not (arg == cmake_dir or arg.startswith(cmake_dir + "/") or arg.startswith(("./", "/"))):
            arg = os.path.join(cmake_dir, arg)
        return os.path.normpath(arg[1:] if arg.startswith("/") else arg)

    def target(self, name, cmake):
        return self.targets.setdefault(name, {"cmake": cmake, "sources": [], "links": set(), "incdirs": set()})

    def parse_cmake(self, cmake):
        cmake_dir = os.path.dirname(cmake) or "."
        text = re.sub(r"#[^\n]*", "", self.read(cmake))
        for m in CMAKE_COMMAND.finditer(text):
            cmd, args = m.group(1).lower(), m.group(2).split()
            if not args:
                continue
            if cmd in ("add_library", "add_executable", "os2sel4_task"):
                t = self.target(args[0], cmake)
                for a in args[1:]:
                    p = self.expand(a, cmake_dir) if a not in CMAKE_KEYWORDS and a.endswith((".c", ".S")) else None
                    if p:
                        t["sources"].append(p)
            elif cmd == "target_link_libraries":
                self.target(args[0], cmake)["links"].update(a for a in args[1:] if a not in CMAKE_KEYWORDS
                                                            and "${" not in a and not a.startswith("$<"))
            elif cmd == "target_include_directories":
                for a in args[1:]:
                    p = None if a in CMAKE_KEYWORDS else self.expand(a, cmake_dir)
                    if p and (self.root / p).is_dir():
                        self.target(args[0], cmake)["incdirs"].add(p)

    @staticmethod
    def component(path):
        parts = path.split("/")
        return "/".join(parts[:2]) if parts[0] in ("lib", "servers", "test") and len(parts) > 2 else parts[0]

    def components_of(self, name):
        t = self.targets[name]
        comps = {self.component(s) for s in t["sources"]}
        d = os.path.dirname(t["cmake"])
        if d and d != "lib":
            comps.add(self.component(d + "/x/x"))
        return comps

    def closure(self, name):
        """The target and everything it links, directly or not."""
        seen, todo = set(), [name]
        while todo:
            n = todo.pop()
            if n not in seen:
                seen.add(n)
                todo.extend(l for l in self.targets.get(n, {"links": ()})["links"])
        return seen

    def include_dirs(self, comp):
        dirs = set()
        for name in self.targets:
            if comp in self.components_of(name):
                for c in self.closure(name):
                    dirs |= self.targets.get(c, {"incdirs": set()})["incdirs"]
        return sorted(dirs)

    def resolve_include(self, rel_file, kind, name, dirs):
        """Path relative to the root of the header named by an #include, or None."""
        search = ([os.path.dirname(rel_file)] if kind == '"' else []) + list(dirs)
        for d in search:
            p = os.path.normpath(os.path.join(d, name))
            if p in self.file_set:
                return p
        return None

    @property
    def file_set(self):
        if not hasattr(self, "_file_set"):
            self._file_set = set(self.files)
        return self._file_set

    def sources_under(self, comps):
        return [f for f in self.files if f.endswith(SOURCE_SUFFIXES) and self.component(f) in comps]

    def includes(self, rel_file):
        """[(resolved path or None, text of the include)] of a source file."""
        dirs = self.include_dirs(self.component(rel_file))
        text = re.sub(r"/\*.*?\*/|//[^\n]*", "", self.read(rel_file), flags=re.S)
        return [(self.resolve_include(rel_file, m.group(1), m.group(2), dirs), m.group(2)) for m in INCLUDE.finditer(text)]


def under(path, prefixes):
    return any(path == p or path.startswith(p + "/") for p in prefixes)


def check_layer(repo, rule):
    """A1: the layer links and includes nothing forbidden."""
    roots = rule["roots"]
    layer = {n for n, t in repo.targets.items() if under(os.path.dirname(t["cmake"]), roots)
             or n.startswith(rule.get("library_prefix", "\0"))}
    reach = set()
    for n in layer:
        reach |= repo.closure(n)
    found = set()
    for n in sorted(reach):
        t = repo.targets.get(n)
        for d in sorted(t["links"] if t else ()):
            if d in rule["forbidden_targets"]:
                found.add((t["cmake"], f"{n} enlaza {d}"))
    comps = set(roots)
    for n in layer:
        comps |= repo.components_of(n)
    forbidden_include = re.compile(rule["forbidden_include"]) if "forbidden_include" in rule else None
    for f in repo.sources_under(comps):
        for resolved, text in repo.includes(f):
            if resolved and under(resolved, rule["forbidden_paths"]) or forbidden_include and forbidden_include.search(text):
                found.add((f, f"incluye {resolved or text}"))
    return found


def check_link(repo, rule):
    """A2: restricted targets are linked only by the allowed ones."""
    found = set()
    for r in rule["restrict"]:
        for n, t in sorted(repo.targets.items()):
            for d in sorted(t["links"]):
                if d in r["targets"] and n not in r["allowed"]:
                    found.add((t["cmake"], f"{n} enlaza {d}"))
    return found


def check_symbols(repo, rule):
    """A3, A4, A5: a symbol appears only under the allowed prefixes."""
    pattern, found = re.compile(rule["symbols"]), set()
    for f in repo.files:
        if f.endswith(SOURCE_SUFFIXES) and not under(f, rule["allowed"]):
            for m in pattern.finditer(strip_lexical(repo.read(f))):
                found.add((f, m.group(0)))
    return found


def strings_of(value):
    if isinstance(value, dict):
        for k, v in value.items():
            yield k
            yield from strings_of(v)
    elif isinstance(value, list):
        for v in value:
            yield from strings_of(v)
    elif isinstance(value, str):
        yield value


def check_idl(repo, rule):
    """A6: no key or string of the TOML files of the directory matches the pattern."""
    pattern, found = re.compile(rule["pattern"]), set()
    for f in repo.files:
        if f.endswith(".toml") and under(f, [rule["dir"]]):
            for s in strings_of(tomllib.loads(repo.read(f))):
                if pattern.search(s):
                    found.add((f, f"referencia «{s[:60]}»"))
    return found


def check_server_headers(repo, rule):
    """A7: a server does not include a header of another server."""
    base, found = rule["servers"], set()
    servers = {f.split("/")[1] for f in repo.files if f.startswith(base + "/") and f.count("/") > 1}
    for f in repo.files:
        if not f.endswith(SOURCE_SUFFIXES) or not f.startswith(base + "/") or f.count("/") < 2:
            continue
        own = f.split("/")[1]
        for resolved, text in repo.includes(f):
            other = resolved.split("/")[1] if resolved and resolved.startswith(base + "/") else None
            if other is None:
                m = re.search(rf"(?:^|/){re.escape(base)}/(\w+)/", text)
                other = m.group(1) if m and m.group(1) in servers else None
            if other and other != own:
                found.add((f, f"incluye {resolved or text}"))
    return found


def function_spans(text):
    """[(name, start, end, name_at)] of the function bodies of a C text without comments or strings.

    name_at is where the name of the function starts in its definition."""
    depth, at_start = 0, {}
    for i, c in enumerate(text):
        if c == "{":
            at_start[i] = depth
            depth += 1
        elif c == "}":
            depth -= 1
    spans = []
    for m in FUNCTION_HEAD.finditer(text):
        open_at = m.end() - 1
        if at_start.get(open_at) != 0:
            continue
        depth, i = 0, open_at
        while i < len(text):
            depth += (text[i] == "{") - (text[i] == "}")
            if depth == 0:
                break
            i += 1
        spans.append((m.group(1), open_at, i, m.start(1)))
    return spans


OUTSIDE_FUNCTIONS = "<fuera de funciones>"


def check_functions(repo, rule):
    """A8.1, A8.2: an identifier appears, under a directory, only inside the allowed functions.

    An «allowed» entry with «uses» admits only those identifiers in its
    function (D-277); without it, every identifier of the rule. The name of a
    function in its own definition is not a use."""
    pattern, found = re.compile(rule["identifiers"]), set()
    allowed = {}
    for a in rule["allowed"]:
        allowed.setdefault((a["file"], a["function"]), set()).update(a.get("uses", [None]))
    for f in repo.files:
        if not f.endswith(SOURCE_SUFFIXES) or not under(f, [rule["dir"]]) or f in rule.get("ignore_files", []):
            continue
        text = strip_lexical(repo.read(f))
        spans = function_spans(text)
        heads = {at for _, _, _, at in spans}
        for m in pattern.finditer(text):
            if m.start() in heads:
                continue
            name = next((n for n, a, b, _ in spans if a < m.start() < b), OUTSIDE_FUNCTIONS)
            uses = allowed.get((f, name), set())
            if None not in uses and m.group(0) not in uses:
                found.add((f, f"{m.group(0)} en {name}"))
    return found


CHECKS = {"layer": check_layer, "link": check_link, "symbols": check_symbols, "idl": check_idl,
          "server_headers": check_server_headers, "functions": check_functions}


def read_rules(path):
    """Returns (config, errors) of the rules file."""
    try:
        config = tomllib.loads(Path(path).read_text(encoding="utf-8"))
    except (OSError, tomllib.TOMLDecodeError) as e:
        return {"rule": []}, [f"no se pudo leer {path}: {e}"]
    errors, ids = [], set()
    for r in config.get("rule", []):
        rid = r.get("id", "?")
        if rid in ids:
            errors.append(f"regla {rid} repetida")
        ids.add(rid)
        if r.get("kind") not in KINDS:
            errors.append(f"regla {rid}: tipo desconocido «{r.get('kind')}»")
        if r.get("kind") == "functions":
            for a in r.get("allowed", []):
                for u in a.get("uses", []):
                    if not re.fullmatch(r["identifiers"], u):
                        errors.append(f"regla {rid}: «{u}» de {a.get('file')}:{a.get('function')} no es un identificador de la regla")
        for e in r.get("exception", []):
            if not str(e.get("reason", "")).strip() or "file" not in e or ("detail" not in e and "symbols" not in e):
                errors.append(f"regla {rid}: excepción sin archivo, detalle o justificación: {e}")
    return config, errors


def exceptions_of(rule):
    """{(file, detail): reason} of a rule, with the symbol lists expanded."""
    out = {}
    for e in rule.get("exception", []):
        for detail in e.get("symbols", [e.get("detail")]):
            out[(e["file"], detail)] = e["reason"]
    return out


def run(root, rules_path):
    """Returns (config, errors, {rule id: (findings, exceptions)})."""
    config, errors = read_rules(rules_path)
    results = {}
    if errors:
        return config, errors, results
    repo = Repo(root, config.get("exclude", []))
    for rule in config["rule"]:
        results[rule["id"]] = (sorted(CHECKS[rule["kind"]](repo, rule)), exceptions_of(rule))
    return config, errors, results


def compare(findings, exceptions):
    """Returns (new, stale): findings with no exception and exceptions with no finding."""
    new = [f for f in findings if f not in exceptions]
    stale = sorted(set(exceptions) - set(findings))
    return new, stale


def main(argv):
    mode = argv[1]
    rules = argv[2] if len(argv) > 2 else str(REPO / "docs/reglas-arquitectura.toml")
    detail = argv[3] if len(argv) > 3 else None
    root = argv[4] if len(argv) > 4 else str(REPO)
    config, errors, results = run(root, rules)
    texts = {r["id"]: r.get("text", "") for r in config["rule"]}

    if mode == "list":
        for rid, (findings, _) in results.items():
            for f, d in findings:
                print(f"{rid}  {f}  {d}")
        return 0

    problems, lines, total = list(errors), [], 0
    for rid, (findings, exceptions) in results.items():
        new, stale = compare(findings, exceptions)
        total += len(exceptions)
        for f, d in new:
            problems.append(f"{rid}: nuevo {f}: {d}")
        for f, d in stale:
            problems.append(f"{rid}: excepción obsoleta {f}: {d} (ya no hay hallazgo: bórrela)")
        lines.append(f"{rid}: {texts[rid]}")
        for f, d in findings:
            lines.append(f"  {'excepción' if (f, d) in exceptions else 'NUEVO'}: {f}: {d}")
    if detail:
        Path(detail).parent.mkdir(parents=True, exist_ok=True)
        Path(detail).write_text("\n".join(lines + [f"PROBLEMA: {p}" for p in problems]) + "\n", encoding="utf-8")
    for p in problems:
        print(f"arquitectura: {p}")
    if problems:
        print(f"arquitectura: FALLA, {len(problems)} problemas, {total} excepciones"
              + (f" (detalle en {detail})" if detail else ""))
        return 1
    print(f"arquitectura: ok, 0 nuevos, {total} excepciones")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
