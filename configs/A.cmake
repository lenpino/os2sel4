# Configuration A: QEMU with hvf, without VT-x (Spec S1). Initial CMake cache.
set(OS2SEL4_CONFIG "A" CACHE STRING "Configuración de os2sel4")

set(KernelPlatform "pc99" CACHE STRING "")
set(KernelSel4Arch "x86_64" CACHE STRING "")
set(KernelVerificationBuild OFF CACHE BOOL "")
set(KernelVTX OFF CACHE BOOL "")
set(KernelX86_64VTX64BitGuests OFF CACHE BOOL "")
set(KernelIOMMU OFF CACHE BOOL "")
set(KernelDebugBuild ON CACHE BOOL "")
set(KernelPrinting ON CACHE BOOL "")
set(KernelMaxNumNodes 1 CACHE STRING "")

# Neither QEMU with hvf nor TCG expose INVPCID (materialized risk, see S1).
set(KernelSupportPCID OFF CACHE BOOL "")
