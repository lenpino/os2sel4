# Configuration B: VMware Fusion, with nested VT-x (Spec S1). Initial CMake cache.
set(OS2SEL4_CONFIG "B" CACHE STRING "Configuración de os2sel4")

set(KernelPlatform "pc99" CACHE STRING "")
set(KernelSel4Arch "x86_64" CACHE STRING "")
set(KernelVerificationBuild OFF CACHE BOOL "") # required by KernelVTX
set(KernelVTX ON CACHE BOOL "")
set(KernelX86_64VTX64BitGuests OFF CACHE BOOL "") # 32-bit guests
set(KernelIOMMU OFF CACHE BOOL "") # no VT-d in the MVP
set(KernelDebugBuild ON CACHE BOOL "")
set(KernelPrinting ON CACHE BOOL "")
set(KernelMaxNumNodes 1 CACHE STRING "")
