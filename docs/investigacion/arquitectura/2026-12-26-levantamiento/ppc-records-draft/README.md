# Transfer records of OS/2 PPC: pilot

27 December 2026. Three records to test
[ppc-transfer-rules.md](../ppc-transfer-rules.md). **The promoter approved
them on 28 December 2026.** They can be cited by identifier and class, within their limits.

**Approved with data pending:** the version of OS/2 PPC and the complete SHA-256 of the
binaries. The `RE-P` statements of PPC-SHUT-001 are not validated either, so they do not
support a design argument. The folder keeps its name so that the links do not break. The
records are not in the documentation MCP yet.

| Record | Subject | Main class | What it tests |
| --- | --- | --- | --- |
| [PPC-FS-001](PPC-FS-001.md) | Locks of a file during a read or write | `RE-C` | A behaviour that differs in part from the documentation |
| [PPC-CON-001](PPC-CON-001.md) | Separation of the console | `RE-I` | What interfaces alone can say |
| [PPC-SHUT-001](PPC-SHUT-001.md) | End of the system | `RE-P` | A negative result and a weak method |

**Who wrote them.** For the pilot, the assistant that wrote this survey, from the reports
and findings of the investigation, commit `9bdd78f`. The analysis agent completes them,
because that assistant no longer reads the repository. It opened no binary and did not see
the raw evidence, which was not delivered.

**What they wait for.** Section 3 of
[ppc-validation-request.md](../ppc-validation-request.md) says what each one lacks.

## What the pilot shows

1. **No record is complete yet.** The list asks for the version of OS/2 PPC and
   the complete SHA-256 of each binary. The version is not in the delivery. The hash is
   short for two of the binaries used here, and absent for the others.
2. **One class for each record is not enough.** All three mix classes, so the class
   goes at the start of each statement.
3. **Text strings had no class.** They are not interfaces: they are read in the data of the
   file. The rules now count them as `RE-C`.
4. **The records are short, about one page.** The report on locks that PPC-FS-001
   summarizes is several times longer, and its names and numbers were not needed.
5. **The reviewer cannot check the evidence,** only the text, the classes and the origin.
   To check a statement, he must ask the investigation to show it, or to validate it.
