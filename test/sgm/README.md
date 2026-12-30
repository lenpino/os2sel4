# sgm: the wait of another process while a large file is deleted

Spec SG, section 8, «Measurement of R5». Measurement image for B only, built by
`scripts/build.sh B sgm`. Like `h9cm`, it is not part of `scripts/ci.sh`: it
measures performance and depends on the machine.

- **Content:** the servers of `test/sg/image/` and the guest `SGM.EXE`
  (`sgm.c`) in the bootfs.
- **Disk:** the H9 template with nine files, of 1, 8 and 32 MB for each
  operation (`scripts/sgm.py disco`).
- **Measurement:** one process calls one operation without stop during a window
  of 12 288 million cycles (about 3.5 s). 500 ms after it starts, the other one
  deletes a file. The first keeps the longest time between two answers and when
  it began. The operations are `DosQueryCurrentDisk`, which `os2` serves,
  `DosSetFilePtr` on a file of the bootfs, which `files` serves without the
  disk, and none, where the process only reads the clock. The last one shows
  for how long the processor was not given to it. Each operation has one window
  without a delete.
- **Buffers at the end of a page:** the same guest first makes the calls of
  section 5 of the spec with each size of its table, and the buffer against the
  end of the last committed page. One byte too many would end the program.
- **Output, on COM1:** `S0 SGM.<case> <field>=<value>`. Times are in units of
  1024 cycles.
- **Test:** `scripts/test-sgm.sh B [runs]` makes each boot on a fresh disk. The
  host checker must find nothing in the image written, and the images of all
  the boots must be equal. The runs go to `out/corridas/sgm/`, with the summary
  of `scripts/sgm.py resumen`.

The time stamp counter advances in coarse steps under VMware Fusion (H9a R3,
section 6): a time of a few milliseconds is not a measurement.
