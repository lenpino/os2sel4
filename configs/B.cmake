# Configuración B: VMware Fusion, con VT-x anidado (Spec S1). Caché inicial de CMake.
set(OS2SEL4_CONFIG "B" CACHE STRING "Configuración de os2sel4")

set(KernelPlatform "pc99" CACHE STRING "")
set(KernelSel4Arch "x86_64" CACHE STRING "")
set(KernelVerificationBuild OFF CACHE BOOL "") # lo exige KernelVTX
set(KernelVTX ON CACHE BOOL "")
set(KernelX86_64VTX64BitGuests OFF CACHE BOOL "") # invitados de 32 bits
set(KernelIOMMU OFF CACHE BOOL "") # sin VT-d en el MVP
set(KernelDebugBuild ON CACHE BOOL "")
set(KernelPrinting ON CACHE BOOL "")
set(KernelMaxNumNodes 1 CACHE STRING "")
