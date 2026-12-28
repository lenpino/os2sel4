# PPC-CON-001: separation of the console

**State:** approved by the promoter on 28 December 2026, with the data marked «Missing»
still pending. **Question:** Q9 and Q11 of the plan.

## Statements

1. `RE-I` The console is divided into separate modules: a driver for keyboard, pointer and
   display; a service of sessions and events (`EWS`) with a client library; a video
   library (`VIDEOPMI`); and a library for text programs (`OS2CHAR`).
2. `RE-I` The families VIO, KBD and MOU are published by `OS2CHAR`, and no other module of
   the copy publishes them. Only 32-bit interfaces were found.
3. `RE-I` `OS2CHAR` depends on the client library of `EWS`, on the video library and on
   Presentation Manager.
4. `RE-I` The program of `EWS` imports from the OS/2 system library and from Presentation
   Manager. It is therefore not free of OS/2 in this copy, although it is documented as a
   neutral service.
5. `RE-I` The driver has an interface to grant the console, to revoke it, and to be told
   whether a client is ready. Its client side is in `EWS`, in the video library, in the
   program of the start logo and in a virtual terminal.
6. `RE-I` The program that shows the messages of the start uses another video library, and
   has no part in that interface.
7. `INF` The driver is the arbiter of who owns the console at each moment, below the
   sessions of `EWS`.

## Origin

| | |
| --- | --- |
| Investigation | `os2ppc-internals`, commit `9bdd78f`: F8a §2 to §6; findings H0115 to H0119 and H0122 |
| Copy studied | Modules named above. **Missing:** SHA-256 of all of them, and version of OS/2 PPC |
| Method | Imports, exports, symbols, declared dependencies and configuration. No instructions were read |

## Limits

- The evidence is static, and does not prove a behaviour observed in execution.
- A dependency or a symbol does not prove a call, nor its order. What `EWS` uses from
  Presentation Manager is not known.
- «Not found» in statement 2 is a search by name.
- Statement 6 does not exclude another way of coordination.
- Later reports of the investigation study the behaviour by reading instructions. They are
  not used here, so that the record shows what interfaces alone can say.

## Against the documentation

| Statement | Result | Source |
| --- | --- | --- |
| 1 | Agrees | *First Look*, p. 32 (driver, `EWS`), p. 99 (`VIDEOPMI`), p. 102 (`OS2CHAR`) |
| 3 | Agrees in part: `OS2CHAR` is described as a component of Presentation Manager, and calls to `VIDEOPMI` are described | *First Look*, p. 102 |
| 2 | Agrees for VIO: most of its calls are offered in 32 bits. KBD and MOU: not located | *First Look*, p. 101 |
| 4 | Neutral by design; the dependency is not described | *First Look*, p. 31 |
| 5, 7 | Adds. The sharing of the console is described only through `EWS` | *First Look*, p. 32 |
| 6 | Not located in the pages consulted | |

## Review

| Point of the list | Result |
| --- | --- |
| 1. Nothing that must not cross | |
| 2. Not too close to the original | |
| 3. A class for each statement | |
| 4. Origin, copy and limits | Not complete: see «Copy studied» |
| 5. IBM pages read in the original | |
| 6. Static evidence not presented as execution | |
| Reviewer and date | The promoter, 28 December 2026. He approved the record as a whole, without a result for each point |
