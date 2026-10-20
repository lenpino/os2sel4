Transporte básico de gen_transport.h sobre IPC de seL4 para tareas nativas (S3; D-24, D-52).
Palabras de mensaje de 64 bits (`seL4_Word`) desde la enmienda S8 (D-127); una respuesta
mal formada llega con `nwords` = 0.
Desde S9 (R2; D-200), `transport_reply_saved(cap, m)` responde por una cap de respuesta
guardada con `seL4_NBSend` (respuesta diferida de `lib/srvloop`).
