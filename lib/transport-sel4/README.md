Transporte básico de gen_transport.h sobre IPC de seL4 para tareas nativas (S3; D-24, D-52).
Palabras de mensaje de 64 bits (`seL4_Word`) desde la enmienda S8 (D-127); una respuesta
mal formada llega con `nwords` = 0.
Desde S9 (R2; D-200), `transport_reply_saved(cap, m)` responde por una cap de respuesta
guardada con `seL4_NBSend` (respuesta diferida de `lib/srvloop`).
Desde SM (R1; D-244), `transport_signal(cap)` señala la notificación de la ranura `cap` con `seL4_Signal` y no hace nada más: sin colas, hilos, reintentos ni sincronización. Es la fachada con la que `servers/time` entrega `time.alarm` (A3 autoriza `seL4_Signal` aquí y no en `servers/time`).
