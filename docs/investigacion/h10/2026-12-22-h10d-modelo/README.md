# Model of the interruption protocol of H10d

Evidence of D-348 (4), written and run by the architect on 22 December 2026,
before any code. It is a model, not the product.

- Run: `python3 -B h10d_modelo.py` (about one minute; only the standard
  library). Output: `salida.txt`.
- It walks every order of the messages between thread 1 with its monitor,
  `os2` and one server, with no assumption on priorities or cores.
- **[OBS]** 756 scripts, 3 433 870 states, no violation; the seven mutants are
  detected.
- **Limits:** one server, one process that restarts, up to three keys and two
  data items, scripts of at most two calls and a handler of at most three. It
  does not cover the three servers together, nor two processes that reuse a
  PID. The host test of stage d1 covers them over the real cores.
