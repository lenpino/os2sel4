# BUG-019 · H9b R2 · P3 · Open

- **Location.** [Root-entry validation](../../../lib/files/fat16.c#L100) precedes [the type rule](../../../lib/files/fat16.c#L119). Introduced in `704ae2f`. Verified at `2741e83`.
- **Contract.** H9b, Model §2, determines the FAT type by the cluster count and reports why it refuses FAT12 and FAT32. FAT32 has `BPB_RootEntCnt=0`, since its root resides in the data region. [The project's FAT references](../../fuentes.md#L229) record the geometry and type rule.
- **Reproduction.** [`h9_disco.c`](../../../test/review/h9_disco.c) mounts directly through the partition interface using a simulated FAT32 BPB. The volume has 70,000 sectors, 32 reserved sectors, two 600-sector FATs, zero fixed root sectors and one sector per cluster. The type rule yields 68,768 clusters. The control mounts a FAT16 BPB through the same interface.
- **Observation.** The FAT16 control returns `FAT16_OK`. The FAT32 geometry returns `FAT16_RAIZ` (8) instead of `FAT16_ES_FAT32` (15). The existing FAT32 boundary test supplies a nonzero root-entry count and reaches the later check.
- **Impact.** The mount still refuses the volume. If such a BPB reaches the PFS through a partition accepted by the MBR layer, COM2 reports a fixed-root defect in place of the unsupported filesystem type.
