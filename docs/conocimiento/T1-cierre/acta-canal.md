# T1 · Acta del ensayo D-T1-CANAL

La decisión posterior de operación local deja la acreditación de escritura remota automatizada fuera del camino crítico. Esta acta conserva las observaciones y la recomendación del ensayo original. [Guía operativa vigente](operacion.md)

**Resultado del 21 de noviembre de 2026.** Calificación técnica local. Sigue pendiente la acreditación del canal compartido oficial. D-T1-CIERRE conserva el corte técnico `a8ce24e699649e94f9c39c3070c22a3f26e22d91`. D-T1-CANAL autorizó el ensayo por separado. La publicación oficial sigue siendo T0 en `da0c55ca53b6c129c5b247dbc63033ba88c164aa`. [Expediente de cierre](expediente.md) · [Propuesta del canal](canal-oficial.md)

## Configuración comprobada

| Elemento | Evidencia y alcance |
| --- | --- |
| Repositorio candidato | El clon tiene un solo remoto, `bitbucket`, por SSH a `git@bitbucket.org:lenpino/os2sel4.git`. `main` sigue a `bitbucket/main`. El refspec local de descarga cubre `refs/heads/*`. La copia local de `bitbucket/main` estaba en `92caa819947f506dcf7cdd079bc09a2d4eaab195`. La rama local de seguimiento conserva el último estado disponible en el clon. |
| Referencia operativa de T1 | El publicador usa `refs/knowledge/current`. En el clon del proyecto esa referencia está ausente y `current` resuelve T0. El refspec de ramas configurado no trae esta referencia. Su existencia y visibilidad en el servidor siguen sin verificar. |
| Autenticación observada | La consulta Git de solo lectura, con la configuración SSH existente, modo por lotes y verificación estricta de clave de host, llegó a Bitbucket y devolvió `Permission denied (publickey)`, salida 128. El intento inicial dentro del sandbox no resolvió el nombre. La repetición autorizó solo la conectividad de lectura, con la misma identidad SSH. |
| Permisos y actualización | Pendientes la designación del repositorio autoritativo, las identidades efectivas de operador y lectores, la autoridad sobre la clave, las restricciones efectivas sobre la referencia y la ejecución comprobable de la comparación atómica del lado autoritativo. El rechazo de clave ocurrió antes de consultar repositorio o referencia. |

```sh
GIT_SSH_COMMAND='ssh -o BatchMode=yes -o ConnectTimeout=8 -o StrictHostKeyChecking=yes' \
  git ls-remote --exit-code bitbucket refs/heads/main refs/knowledge/current
```

La inspección del candidato remoto fue de solo lectura. El ensayo usó un Git bare temporal para autorizar, materializar, validar y activar las revisiones con el publicador aprobado. Dos procesos ordinarios del mismo usuario compartieron ese repositorio y su backend de referencias `files`. Se reutilizaron las fuentes y aprobaciones sintéticas de R3. Un `git daemon --inetd` desechable, por entrada y salida estándar, permitió publicidad de lectura y rechazó el servicio de recepción. El transporte de los clones de comprobación fue `file://`, con empaquetado Git y repositorios sin alternates. La pérdida de respuesta se indujo cerrando el extremo lector de una tubería entre procesos. El laboratorio reproduce el diseño Git bare con escritor local y separa la vía de lectura por servicio. SSH, los permisos por identidad, las vías administrativas y las políticas de referencia y retención de Bitbucket quedan fuera de esa equivalencia.

## Matriz de calificación

| Control | Prueba y evidencia | Resultado |
| --- | --- | --- |
| Base y acceso | El Git bare parte sin referencia activa y resuelve T0. La vía local de operador ejecuta el publicador. El servicio anuncia lectura y rechaza `git-receive-pack`. | Conforme en el laboratorio. Permisos por identidad en el canal candidato pendientes. |
| Aprobación | La CLI exige un recibo. El publicador rechaza el recibo emitido para el otro candidato. La referencia permanece ausente. | Conforme. Los recibos del ensayo tienen autoridad sintética. |
| Carrera y base obsoleta | Dos PID materializan candidatos distintos sobre T0 y llegan a la barrera justo antes de actualizar la misma referencia. Una operación activa. El segundo intento se rechaza por base obsoleta tras el cambio concurrente. El reintento exacto devuelve `already_accepted`. | Conforme en el repositorio Git bare. |
| Coherencia | Un lector se pausa después de recuperar `knowledge.json` de la publicación activa. Otro proceso activa la recuperación. El lector pausado termina con el mismo resultado e identidad que la consulta anterior. Una nueva consulta desde el clon independiente identifica la publicación recuperada. | Conforme. |
| Interrupción previa | Un escritor termina antes de la comparación de referencia. Una sesión nueva confirma la referencia ausente y T0 vigente. | Conforme. La consulta de estado resuelve el resultado como no activado. |
| Pérdida de respuesta | El cliente pierde la respuesta durante una recuperación. Se consulta el OID anunciado y se inspeccionan el manifiesto y la cadena desde un clon nuevo antes de reintentar. El reintento devuelve el mismo OID y publicación. | Conforme para la pérdida de respuesta entre procesos locales. |
| Recuperación | El contenido de T0 se restaura byte a byte bajo identidad y commit nuevos. El registro incluye el origen restaurado y la predecesora retirada. Se rechazan tanto el candidato perdedor como la solicitud de la publicación retirada. | Conforme. |
| Integridad independiente | El clon sin alternates resuelve las tres entradas, sus artefactos y catálogo. Los recibos de publicación y recuperación se validan en la cadena. `git fsck --connectivity-only` termina correctamente. | Conforme. |
| Aislamiento | Todas las escrituras de ensayo se realizan en repositorios desechables. Los controles de R4 comprueban el rechazo de entradas retrospectivas en la vía ordinaria. | Conforme para el código aprobado. La segregación del eventual servidor queda pendiente. |

Los OID, las identidades de contenido y publicación, las salidas de los rechazos, las huellas de consultas y el resultado del clon constan en la traza. Tres ejecuciones independientes reprodujeron las huellas de los candidatos y los OID de publicación y recuperación para el mismo ganador. La última reprodujo todos los campos de la traza archivada una vez excluidos los PID. El ganador de la carrera y los PID son datos de ejecución. La traza archivada tiene SHA-256 `2ef0b3912b82d7b5dc545d336e74f18bdb1a1f0016a7a877df776858eefb465f`. [Traza del laboratorio](evidencia-canal.json)

## Reproducción y recuperación operativa

Desde el clon con las herramientas aprobadas, ejecutar el ensayo y los controles de integración. La utilidad crea y elimina su propio directorio temporal y rechaza variables Git que puedan redirigir el repositorio. Usar un archivo de salida externo para conservar una nueva traza.

```sh
python3 -B docs/conocimiento/T1-cierre/ensayar_canal.py > /tmp/t1-canal-evidencia.json
python3 -B -m unittest discover -s knowledge/tests -v
python3 -B -m unittest discover -s test/host -p test_kal42.py -v
git ls-tree -r -z --name-only a8ce24e |
  python3 -I scripts/check_kal42.py names scripts/kal42-exceptions.txt
```

Para una operación futura habilitada, conservar antes de enviar la base, el candidato o destino, las huellas y el recibo exacto. Un rechazo explícito se registra con la identidad visible y su motivo. Ante una salida de transporte o respuesta ausente, consultar la referencia en el repositorio autoritativo y verificar el registro del intento y su historial antes de reintentar. Si figura como aceptado y activo, conservar su identidad. Si la base sigue vigente y el intento sigue ausente, reenviar únicamente la operación original. Si se observa otra publicación o una retirada, reconciliar y tramitar la aprobación correspondiente. Cuando la lectura autoritativa también falle, mantener el intento como incierto. Para restaurar un contenido anterior, requerir el acto específico vinculado a la base vigente y al destino, y comprobar el OID, la identidad nueva, el contenido y la procedencia. [Operación T1](operacion.md)

## Controles de integración

- Pasaron las 135 pruebas de conocimiento de T0–R4 en 658,537 segundos. Las 135 se registraron como `ok`, incluidas las contrapruebas de admisión retrospectiva y del canal ordinario.
- Pasaron las 13 pruebas de host de `kal42` y el control de nombres sobre el árbol exacto de `a8ce24e`. La ejecución nativa del envoltorio se detuvo en Bash de macOS al expandir un arreglo vacío. Los mismos programas `stubgen` y `check_kal42.py impl` se ejecutaron directamente y pasaron para `idl`, `s3`, `s9`, `st` y `ejemplo`.
- El diff contra `a8ce24e` confirma identidad de las herramientas aprobadas y las pruebas en `knowledge/`, `scripts/` y `test/`. La CI funcional completa aceptada sigue documentada en `6ca598e`. [Cobertura de la CI entre cortes](expediente.md#cobertura-de-la-ci-funcional-entre-cortes)

## Recomendación y decisiones pendientes

Mantener el canal oficial sin habilitar. La alternativa que ya cuenta con evidencia técnica es un Git bare compartido con el publicador en el entorno autoritativo. Para acreditar esa opción, designar un repositorio equivalente y usar las identidades y permisos efectivos previstos para operador, lectores y administrador. Si se designa Bitbucket, acreditar allí la visibilidad de la referencia, la exclusión de escritores ajenos, la actualización condicionada del lado autoritativo y la retención de los objetos de la cadena. Repetir el ensayo con la ruta de operación y transporte designados antes de presentar su habilitación.

La aprobación de la acreditación acredita el mecanismo bajo políticas concretas. La autorización de operación designa al operador y el canal. La primera publicación requiere el acto sobre su candidato y predecesora exactos. La custodia de credenciales, las vías administrativas, la retención de objetos y la disponibilidad autoritativa siguen siendo riesgos abiertos mientras falte la acreditación.
