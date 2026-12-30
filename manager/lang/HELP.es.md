<!--
In-app Help (gear → Help, F1). Parsed by src/HelpDocument.cs and shown by the Help page. Format:
  # Group            a group in the topic list
  ## Topic           an article
  > Lead.            one line right after the topic title, shown muted under it
  ### Heading        a heading inside the article
  - Item             a list item
  !! TITLE: text     an accent note card
  plain lines        paragraphs (a blank line ends one)
Inline: `code` for files, folders, commands and setting names; **bold** for UI labels and menu paths;
[[Topic]] links to another topic, [[Topic#Heading]] to a heading in it, [[Topic|shown text]] with other text.
-->


# Inicio

## Primeros pasos
> Qué hace el Manager y tu primera instalación en unos pocos clics.

El Manager instala mods de Street Fighter 6 desde tus propias carpetas de mods: archivos ZIP, RAR y 7Z o carpetas normales. Tú eliges cómo entra cada mod en **INSTALAR COMO**, junto a la vista previa del mod:

- **Atuendo extra** añade el mod como una ranura de atuendo nueva a través de Slotsloader. El atuendo original sigue en el juego.
- **Reemplazar original** sobrescribe los archivos del propio juego, como hacen los gestores de mods externos. Los mods de herramienta (scripts de REFramework, plugins y el propio Slotsloader) siempre se instalan así.

### Primer inicio
- En el primer inicio, el Manager busca SF6 a través de Steam y, si encuentra la carpeta de mods de tu gestor de mods externo, la añade como biblioteca. Lo que no encuentra lo pide la página Biblioteca: **Elegir carpeta** para el juego, **Añadir carpeta** para tus mods. Ambas están también en **Ajustes → General**, donde además puedes pegar una ruta o soltar carpetas.
- Añade como biblioteca de mods cada carpeta donde guardes mods descargados.
- Muchos controles dicen lo que hacen cuando dejas el ratón sobre ellos, como los dos lados de **INSTALAR COMO**. Esta Ayuda se abre en cualquier momento con F1 o **Engranaje → Ayuda**.

### Tu primer atuendo extra
- Abre **Biblioteca** y elige un mod. Ctrl+F busca, y Enter abre el primer resultado. También puedes soltar un archivo comprimido o una carpeta en la ventana. Ctrl+Mayús+C copia la ruta del mod seleccionado.
- Arrastra el espacio junto a la lista de mods o a los detalles para cambiar su tamaño; haz doble clic en él para volver al ancho automático. Las ventanas como **Orden de carga** conservan el tamaño que les des.
- **Filtros** muestra una casilla con imagen para cada luchador. El control deslizante cambia el tamaño de las casillas (o mantén pulsada Ctrl y gira la rueda del ratón). Para ver en ellas las imágenes de un mod de retratos sin instalarlo, haz clic derecho en el mod y elige **Usar sus retratos aquí**; haz clic derecho en una casilla para volver a los anteriores.
- La búsqueda también encuentra mods por lo que contienen: `color pack` muestra los packs de colores (mods que son sobre todo archivos de colores, se llamen como se llamen), y `cmd` muestra todos los mods con archivos de colores, primero los packs de colores.
- Marca las opciones que quieras. En los grupos marcados como **Obligatorio** se marca una opción por ti.
- **Archivos principales** marca una opción reconocida por su nombre: se marca por ti, pero no es obligatoria.
- Para combinar a tu gusto, desmarca lo que quieras, también lo que el mod marca como obligatorio. Una línea bajo la imagen de vista previa dice «Puede no funcionar sin» y lo nombra, y **Instalar** sigue funcionando.
- En **INSTALAR COMO**, elige **Atuendo extra**. Si falta REFramework o Slotsloader, un botón debajo los instala; **Instalar** espera hasta que estén. Si REFramework lo instaló tu gestor de mods externo, instálalo o actualízalo allí.
- Revisa **PERSONAJE** y **NOMBRE DEL ATUENDO** y pulsa **Instalar** (o la tecla Espacio).
- Un mod para varios luchadores se instala como un atuendo para cada uno: **PERSONAJE** muestra entonces «Los 9 luchadores». Elige ahí un luchador para instalar solo el suyo.
- Pulsa **Iniciar SF6**. Los atuendos nuevos aparecen en la pantalla de selección de personaje cuando SF6 se ha iniciado.

¿Usas también un gestor de mods externo? Lee después [[Using it with your mod manager|Usarlo con tu gestor de mods]].

## Usarlo con tu gestor de mods
> Conserva tu gestor de mods externo si quieres: el Manager funciona junto a él.

El Manager no toca los mods de ese gestor. No hay nada que cambiar: Atuendo extra y Reemplazar original se eligen para cada mod.

### Mientras tu gestor de mods tiene mods instalados
- Las instalaciones como **Atuendo extra** funcionan como siempre.
- Slotsloader, Native Core y REFramework también se instalan aquí. Si tu gestor de mods instaló REFramework o Native Core, actualízalos allí.
- **Reemplazar original** está desactivado. Los mods PAK y los demás mods de herramienta también esperan, para que dos gestores nunca cambien los mismos archivos del juego.
- La página Instalados muestra sus mods como filas de **Gestor de mods externo**, marcadas con «desinstálalo allí». El Manager no los desinstala uno a uno; usa tu gestor de mods para eso. Solo **Dejar el juego sin mods** los quita todos.

### Mientras tu gestor de mods está abierto
La cabecera muestra «● Gestor de mods abierto». Mientras tus reemplazos usen el método PAK, las instalaciones PAK y cualquier cambio en la página Instalados esperan hasta que lo cierres; un aviso en la parte superior de la página lo indica. Los atuendos extra, los reemplazos con archivos sueltos y las instalaciones nuevas de mods de herramienta siguen adelante. Quitar un PAK sobrante y Dejar el juego sin mods siempre esperan.

### Consejos
- No instales el mismo mod en los dos gestores.
- La carpeta de mods de tu gestor de mods puede ser una de tus **Bibliotecas de mods**, así aquí aparecen las mismas descargas.
- **Ajustes → Archivos del juego y reemplazos → Importar preajuste externo (.prt)** trae un preajuste de tu gestor de mods. Cada fila es una entrada del preajuste, numerada en el orden del preajuste; desmarca una fila para omitir esa entrada. Las entradas posteriores ganan en los archivos de reemplazo compartidos. Al importar, los reemplazos seleccionados se activan arriba del todo en Instalados. Cuando varios archivos comprimidos coinciden con una entrada, haz doble clic en la fila para elegir uno; hasta entonces se omite. La misma descarga en dos bibliotecas cuenta como una sola coincidencia.

### Pasarlo todo al Manager
**Ajustes → Archivos del juego y reemplazos → Migrar mods instalados** trae aquí los mods activos de tu gestor de mods como reemplazos, en el mismo orden. Su carpeta de mods tiene que ser una de tus **Bibliotecas de mods**.

**1. Revisa.** Los mods aparecen en orden de instalación: un mod posterior gana en los archivos compartidos. Para los que indican **Requiere atención**, usa **Buscar comprimido** o **Buscar carpeta** para elegir su descarga. Después elige **Iniciar migración**: el Manager compara cada archivo con el juego y guarda el plan. Todavía no se desinstala nada.

**2. Desinstala allí.** Cuando diga **Tu configuración está guardada**, elige **Uninstall all mods** en tu gestor de mods y ciérralo. Cierra también SF6.

**3. Se instala aquí.** El Manager continúa solo: comprueba que han vuelto los archivos originales del juego y luego instala los mods. El último de la lista queda arriba del todo en Instalados.

- ¿Has cerrado la ventana? Usa allí **Reanudar migración**. Conserva las descargas hasta que termine.
- **Olvidar plan** elimina el plan guardado. Los mods que ya se desinstalaron allí no se vuelven a instalar.
- **No se puede migrar**: un mod instalado como PAK de parche numerado o con otro método de instalación. Desinstálalo antes allí e instálalo tú aquí.

# En detalle

## Reemplazar original
> Sobrescribe los archivos del propio juego, con una comprobación previa y una restauración exacta al desinstalar.

Elige un mod y selecciona **Reemplazar original** en **INSTALAR COMO** (Tab cambia de modo en la Biblioteca). Los mods PAK y los mods de herramienta pasan a este modo solos. Un mod sin atuendo (sonidos, partes compartidas o datos del juego) también se abre en él; puedes cambiarlo igualmente.

### Método PAK o cargador de archivos sueltos
Elígelo en **Ajustes → Archivos del juego y reemplazos → Método de reemplazo**:

- **Automático** (el predeterminado) usa el cargador de archivos sueltos si está activado cuando instalas tu primer reemplazo y, si no, el método PAK. Todos los reemplazos comparten un mismo método.
- **Cargador de archivos sueltos de REFramework** pone los archivos en la carpeta `natives` del juego y no cambia ningún PAK. SF6 solo los lee mientras el cargador está activado. Si el cargador está desactivado al instalar, el Manager usa el método PAK y lo indica.
- **Método PAK** funciona sin REFramework. Invalida las entradas de los PAK del juego de los archivos reemplazados y las restaura exactamente al desinstalar.
- Un mod que es solo un archivo `.pak` se añade como siguiente PAK de parche.

Cambiar el método convierte los reemplazos instalados; **Deshacer** los vuelve a convertir.

### Reemplazar original y atuendos extra
Un atuendo extra se crea a partir de uno de los atuendos del luchador y usa los archivos de ese atuendo allí donde no trae los suyos. Un reemplazo sobre ese atuendo también se ve en esos atuendos extra. El Informe lo advierte y los nombra; para dejarlos como están, instala el mod como Atuendo extra.

### Prioridad y conflictos
- En la página Instalados, **Filtros → Reemplazos** muestra los reemplazos y los mods de herramienta por orden de prioridad: el **#1** está arriba del todo y gana en los archivos que comparten varios mods, como el mod que se carga el último en otros gestores de mods. Lo último que instalas pasa a ser el #1; arrastra una fila o usa **Subir** y **Bajar** (la fila se mueve al instante y el orden se guarda poco después de tu último clic).
- Antes de instalar, **REEMPLAZA** en el inspector y el pie nombran cualquier mod instalado para el mismo atuendo. El enlace **Desinstalar «nombre»** quita ese otro mod.
- La etiqueta **N archivos compartidos** de la página Instalados muestra qué mods comparten archivos y cuál gana.
- Instalar otra combinación de opciones de un mod que ya tienes instalado lo reemplaza y lo pone arriba del todo. **Reinstalar** después de que cambie el origen mantiene su posición.

### El Informe

Para un **atuendo extra**, el Informe revisa los archivos seleccionados al abrir la vista previa. **Corregido automáticamente** agrupa las reparaciones automáticas por tipo. La fila de archivos de colores cuenta los archivos afectados y las firmas desactualizadas. Expande una fila para ver las rutas exactas y cada hallazgo. Expande los recuentos de archivos para ver qué archivos no tienen ningún parche conocido y cuáles quedan fuera de esas comprobaciones. En **Instalados**, el Informe lee los archivos actuales del atuendo, muestra las reconstrucciones de muestras de color verificadas de instalaciones más recientes y señala los archivos que faltan o han cambiado. Slotsloader aplica sus propias reparaciones al crear la ranura.
La comprobación se hace sola, y el pie dice «Listo para instalar» o «No se puede instalar» con el primer problema. Pulsa **Informe** para ver el informe completo: problemas, otros mods para el mismo atuendo, advertencias, correcciones y notas. **Comprobar** la repite.

### Reaplicar y desinstalar
Las instalaciones desde archivos comprimidos mantienen una única copia extraída activa en el juego. El Manager guarda en su almacén de reemplazos los archivos desactivados, sobrescritos y reparados. Para convertir instalaciones antiguas, abre **Ajustes → Archivos del juego y reemplazos → Recuperar espacio**. Indica cuánto espacio puede liberar y pregunta antes. El Manager comprueba el archivo comprimido, el archivo instalado y la copia guardada antes de liberar espacio. Esta opción de un solo uso desaparece cuando la limpieza termina correctamente.

Puedes cambiar el nombre de un archivo comprimido en la Biblioteca. Si lo mueves o le cambias el nombre fuera del Manager, añade en Ajustes la biblioteca de destino y actualiza. El Manager vuelve a vincular un archivo comprimido único con el mismo contenido. Una reparación puede usar cualquier copia idéntica, pero para vincular el mod a una de dos copias idénticas, deja solo una en las bibliotecas configuradas y vuelve a actualizar. Si eliminas un archivo comprimido, el mod instalado sigue funcionando. Pero reparar un archivo del juego perdido puede necesitar entonces la descarga original.

En la pestaña Instalados, **Informe** comprueba los archivos desplegados del reemplazo seleccionado, nombra los mods más arriba en la lista que aportan algunos de sus archivos y muestra las correcciones registradas al instalar. No cambia nada. **Desactivar** saca un mod del juego y lo conserva; un mod desactivado muestra **Activar**.

Tras una actualización de SF6 o una comprobación de archivos de Steam, el aviso de archivos del juego ofrece **Reaplicar**. También puedes usar **Ajustes → Archivos del juego y reemplazos → Reaplicar todo**. Desinstalar restaura exactamente los archivos originales y no guarda ninguna copia, así que reinstala desde la Biblioteca para recuperar el mod.

### SF6 Mod Suite

El ZIP todo en uno de Wael tiene una casilla para cada función: Recording Manager, Color Mod, Custom Combos, Training Lab y Zen Mode, con sus partes más pequeñas un poco más adentro. Marca lo que quieras y pulsa **Instalar**. Para cambiarlo más tarde, cambia las casillas e instala de nuevo.

- Tu REFramework se queda como está. La copia de la suite nunca se instala.
- Slotsloader y Native Core solo tienen casilla cuando la copia de la suite es más nueva que la tuya, o si no tienes ninguna. Cada uno se instala por separado, y Slotsloader sigue en modo Manager.
- **Solo sin conexión** detiene todo lo que la suite hace en línea. El juego en línea de SF6 sigue igual. En el juego es **Desactivar funciones en línea**, en Opciones > Interfaz > Otros ajustes. Se queda como lo dejaste al desinstalar la suite.
- Un ZIP más nuevo de la suite actualiza la instalada y conserva tus casillas.

## Correcciones automáticas
> Lo que el Manager repara en los mods antiguos al instalarlos.

Los mods se hacen para el juego tal como era el día en que se publicaron. Cada instalación con **Reemplazar original** recibe estas correcciones en la copia que instala. El mod de tu biblioteca nunca se modifica.

- Los archivos de colores con una firma de tipo anterior a una actualización del juego reciben la firma actual.
- Los archivos de colores con la organización de 2023 se convierten a la organización actual.
- Las texturas con el sufijo antiguo `.tex.143230113` y las mallas con un sufijo anterior se renombran a la versión actual.
- Se reparan las tablas de mips de texturas con un pitch de fila incorrecto o con mips cuyo tamaño sale de una altura redondeada hacia arriba. Las instalaciones como escenario extra reciben la misma corrección.
- Una textura que es la imagen original de SF6 en menor resolución se cambia por la más nítida de SF6. Las imágenes propias del mod se quedan como están.
- Los archivos de muestras de color de la pantalla de selección desactualizados se reconstruyen a partir del archivo actual del juego, conservando los colores del mod.
- Los archivos de escenarios y de escenas con una firma de tipo anterior a una actualización del juego reciben la actual, también dentro del `.pak` del mod, cuando los archivos del propio juego muestran que la organización no ha cambiado. Las instalaciones como Escenario extra reciben la misma corrección.

### Dónde las ves
El pie las cuenta («3 corregidos automáticamente»). El Informe las muestra en **Corregido automáticamente** y por archivo. En la página Instalados, los detalles de un reemplazo muestran cada archivo con su corrección.

### Cuando un archivo no se puede corregir
El Informe muestra en su lugar una advertencia, como «Tabla de mips de textura dañada…; no se pudo reparar, puede que no cargue» o «Se deja tal cual la organización antigua de…; puede que sus colores no carguen». Las advertencias no bloquean la instalación. Te dicen qué parte puede no verse en el juego.

### Atuendos extra
Slotsloader repara él mismo los atuendos extra, en cada inicio de SF6 en el que algo haya cambiado, en los archivos que escribe en su propio PAK. El Manager también reconstruye las muestras de color desactualizadas de la pantalla de selección en la copia que instala. El mod de tu biblioteca nunca se modifica.

El Manager no cambia los mods que instala tu gestor de mods externo; las correcciones que reciban vienen de ese gestor. La reconstrucción de muestras de color y la reparación de cambios de personaje de más abajo solo están en SLM.

### Reparación de cambios de personaje
El Manager comprueba automáticamente los cambios de personaje al instalar y reinstalar. Repara la firma de escena que cambió con la actualización de Alex y ciertos archivos de físicas de Mai y Elena cuando sus versiones antiguas se pueden verificar con el juego actual. Slotsloader aplica estas reparaciones a los atuendos extra cuando los regenera.

## Atuendos extra
> Ranuras de atuendo nuevas a través de Slotsloader, con los atuendos originales intactos.

### Antes de empezar
Los atuendos extra necesitan REFramework y Slotsloader en la carpeta del juego. En el modo Atuendo extra, aparece un botón bajo **INSTALAR COMO** mientras falte alguno o esté desactualizado, e **Instalar** está desactivado mientras falte alguno. Un clic en el botón instala lo que falte de REFramework, Slotsloader, Native Core y 7-Zip (para los mods RAR y 7Z); si REFramework lo instaló tu gestor de mods externo, una línea ahí indica que lo actualices allí. **Ajustes → Archivos del juego y reemplazos → REFramework y Slotsloader** tiene el mismo botón. **Desinstalar dependencias** quita ahí el Slotsloader y el Native Core que instaló este Manager, si solo reemplazas atuendos. REFramework, tus mods y los archivos de tus atuendos extra se quedan; **Instalar dependencias** los vuelve a poner.

### Ranuras y nombre del atuendo
- **PERSONAJE** es el luchador para el que es el mod. El Manager no pasa un mod a otro luchador.
- **NOMBRE DEL ATUENDO** es la ranura. Cada nombre es una carpeta en `reframework\costume_mods\<Character>\<Outfit name>`.
- Instalar con un nombre que ese luchador ya tiene actualiza esa ranura. Un nombre nuevo añade una ranura, así que pueden convivir varias variantes de un mismo mod. Pasa el cursor por el nombre o por **Instalar** para ver cuál de las dos («Actualiza esta ranura.» o «Añade una ranura nueva.»). Otro mod cuyo nombre ya está ocupado (una copia editada de un zip) recibe el nombre con « 2» añadido, para quedar junto al primero; escribe el nombre del primero para reemplazarlo («Reemplaza esta ranura, instalada desde …»).
- El Manager sugiere un nombre a partir del mod y de las opciones marcadas. Escribe el tuyo para conservarlo.
- **Restablecer** vuelve a poner las marcas predeterminadas del mod.
- Slotsloader numera las ranuras nuevas la próxima vez que se inicia SF6. Hasta entonces, la fila de Instalados dice «Reinicia SF6 para cargarlo».
- Slotsloader muestra hasta 100 atuendos extra por luchador.

### Instalar todas las variantes
Para un archivo comprimido con varias opciones, **Instalar todas las variantes** copia el archivo comprimido entero en `reframework\costume_mods\<Character>\`, como si lo soltaras tú ahí. Slotsloader crea entonces normalmente un atuendo por combinación (hasta 50 por mod). Los mods hechos para un gestor de mods externo reciben uno por cada opción de forma.
Cuando un mod ZIP muestra opciones de un archivo complementario (marcadas como **Complemento** en la lista), la copia las incluye, así que también se crean sus combinaciones. Haz clic derecho en una opción para abrir su archivo comprimido en el Explorador.

### Opciones que se cambian en el juego
Las opciones marcadas que reemplazan el mismo archivo (varios cuchillos, por ejemplo) van juntas a un solo atuendo extra y se cambian en las **Costume options** del juego (también desde el emparejamiento); la última marcada es la que se lleva primero, y **None** da la del propio atuendo. El pie cuenta las elecciones. **Opciones de atuendo en el juego** (Ajustes > Slotsloader) está siempre activado: estos atuendos dependen de ello.
- **Complementos** (junto a **Restablecer**): marca varias opciones de un grupo de elegir una; también se pueden desmarcar los archivos principales.
- La flecha de **Instalar todas las variantes**: **Instalar como un solo atuendo**, con todas las opciones cambiables en el juego y con vista previa. Después, el botón hace lo último que elegiste.
- **Añadir al atuendo** convierte las opciones que comparten un archivo en una elección de ese atuendo.

### Nombre en el juego
Selecciona un atuendo extra en **Instalados** (o una fila de **Orden de carga**) y pulsa **Nombre en el juego** (o la tecla **F2**). Fija nombres cortos para el atuendo, sus copias de **Instalar todas las variantes** y sus filas y opciones de opciones de atuendo (con **Nombres de mods en las listas de atuendos** activado), a partir del siguiente inicio de SF6. Las copias, filas y opciones reciben nombres cortos por defecto; una casilla vacía mantiene el nombre que se ve en gris.

### Escenario extra
Un mod de escenario se abre con **INSTALAR COMO** mostrando **Escenario extra** (necesita el Slots Loader de Wael) y **Reemplazar original**.
- Las imágenes de los escenarios necesitan SF6 Native Core; sin él, los escenarios cargan con las imágenes del juego. Un botón bajo **INSTALAR COMO** lo instala.
- Cada opción marcada se convierte en una variante de su escenario: ARRIBA / ABAJO en la selección de escenario la elige, y el original sigue siendo una opción. Un escenario totalmente nuevo tiene su propia casilla en Ajustes de combate, Entrenamiento y Repeticiones.
- Una opción empieza marcada; si hay varias, marca las variantes que quieras (todas, si quieres).
- **Reproducir**, junto al nombre de una opción, reproduce la música que trae esa opción.
- Va a `reframework\stage_mods\<Mod name>\`; al volver a instalar se actualiza. La página Instalados muestra una fila de **Escenario extra** cuyo **Desinstalar** lo elimina. Un script de REFramework que viene con el escenario va a `reframework\autorun` y se va con él, salvo que lo hayas cambiado; un script con el mismo nombre de otro mod se deja como está. Una opción de música que solo elige una canción del juego va junto con la opción de escenario que marques con ella, para que ese escenario la reproduzca.
- Si otro mod reemplaza el mismo escenario, el escenario extra conserva su aspecto, con la escena, los objetos y la música del juego donde no tiene los suyos. Necesita un Slotsloader más nuevo que 1.47.1.4.
- Los mods de escenario que vienen como `.pak` también aparecen al buscar «stage» en la biblioteca.

### Añadir al atuendo
**Añadir al atuendo** copia solo las opciones marcadas (una opción de pelo de un paquete, por ejemplo) en un atuendo extra que el Manager ya instaló. Los archivos con el mismo nombre se reemplazan y no cambia nada más. Los archivos hechos para otra ranura de atuendo no pueden ir en él, así que esos atuendos no se pueden elegir. La página Instalados muestra lo que se añadió; **Piezas añadidas** las reordena o las quita (gana la de más arriba).

Un mod de VFX de un personaje, como proyectiles nuevos, puede ir así en un solo atuendo extra: ábrelo, elige **Atuendo extra** y luego **Añadir al atuendo**. Solo ese atuendo los muestra. Los mods de atuendo con VFX propios también los traen. Los VFX comunes a todos los personajes, como las chispas de los golpes, siguen siendo los del juego: usa **Reemplazar original** para esos.

### Editar opciones
En la página Instalados, selecciona un atuendo o un reemplazo y pulsa **Opciones**. Aparecen todas las opciones de su mod, con las instaladas marcadas como «instalada»; marca otras y pulsa **Usar estas**. Deshacer vuelve a poner las anteriores. Mayús+clic abre en su lugar la Biblioteca. Dos o más ranuras de un mismo mod se muestran como una fila con «N ranuras»; haz clic en su flecha para ver cada ranura.

### Orden de carga
Selecciona un atuendo extra y pulsa **Orden de carga**. Arrastra los atuendos del luchador a su sitio y pulsa **Guardar orden**. Se aplica la próxima vez que se inicie SF6; cierra antes SF6. Los atuendos que SF6 aún no ha cargado reciben una ranura tras un inicio.

### Lista aleatoria
**Aleatorio**, en la página Instalados, fija lo que elige Aleatorio: **En orden** o **Barajada**, con repeticiones y los colores que puede llevar cada atuendo (sin marcar ninguno: cualquiera). Arrastra las filas para ordenarlas. **Aleatorio** mantiene la elección habitual. Los atuendos que añade una actualización del juego aparecen aquí por sí solos.

### Maestros del World Tour
**World Tour**, en la página Instalados, fija qué lleva el maestro de cada luchador en el World Tour: un atuendo del juego, lo tengas o no, o uno de tus atuendos extra. El Atuendo 1 sigue igual en todo lo demás. Se aplica en el siguiente inicio de SF6. Los atuendos hechos a partir del Atuendo 1 son los que mejor encajan; en otros, algunos detalles de la ropa pueden moverse menos. Los atuendos extra nuevos aparecen aquí después de iniciar SF6 una vez.

### Lo que ven los demás jugadores
Los demás jugadores no tienen tus mods: en línea ven tu atuendo extra como uno de los atuendos del juego. Elige cuál en **Ajustes → Slotsloader**, en **Los demás ven tus atuendos extra como**. Tienes que tenerlo; con un luchador sin él ven el Atuendo 1. **Aleatorio** elige uno de los que tienes, y el número junto a cada atuendo indica con qué frecuencia sale (0× = nunca).

### Recetas de atuendos
Una receta anota un atuendo: su mod, sus opciones y las piezas añadidas encima, en orden. En la página Instalados, el icono **Recetas** (o **Recetas** en un atuendo) las muestra: **Instalar como atuendo extra** crea un atuendo nuevo a partir de una, y **Nueva receta** abre el editor con el atuendo seleccionado y sus piezas añadidas. Buscar «recipes» o «rc» encuentra los atuendos que coinciden con una.

### Ahorrar espacio en disco

Slotsloader copia tus atuendos extra en su propio PAK de atuendos, así que sus archivos ocupan espacio dos veces. **Ajustes → Slotsloader → Ahorrar espacio: no guardar dos veces las texturas grandes** vacía las texturas grandes de `reframework\costume_mods` cuando ya están en ese PAK. Los atuendos se ven igual en el juego y el PAK es el mismo.

- Conserva tus mods en la Biblioteca de mods. El Manager recupera una textura del PAK o de su mod siempre que hace falta: al desactivar un atuendo, guardar un preajuste, añadir piezas o eliminar su mod.
- Un atuendo con piezas añadidas, o cuyo mod no está en la biblioteca, conserva todos sus archivos.
- El espacio se libera en el siguiente inicio del juego que crea el PAK. Desmarca la casilla para recuperarlo todo. Necesita un Slotsloader reciente; una línea bajo la casilla lo indica si el tuyo es anterior. En un Slotsloader Manager nuevo está marcada desde el principio; si actualizas uno anterior, un aviso te lo ofrece una vez.
- **Desactivar mods de atuendos** elimina ese PAK, así que antes el Manager recupera todas las texturas. Tarda un momento y necesita todo el espacio en la unidad del juego.
- Un Slotsloader Manager anterior no conoce las texturas vaciadas. `update-rollback` las recupera primero y desactiva esta opción. Desmarca tú la casilla antes de volver a uno de otra forma.

### Jugar sin mods un rato
Ajustes → Archivos del juego y reemplazos → **Desactivar mods de atuendos** desactiva los reemplazos y los atuendos extra. Los mods de herramienta siguen activados. El mismo botón, o el aviso, los vuelve a activar.

### Organizar un paquete
En la biblioteca, haz clic derecho en un ZIP, RAR o 7Z con varias opciones y elige **Reorganizar paquete**. Selecciona una opción para cambiarle el nombre o la regla. Usa **Nuevo grupo** bajo el elemento seleccionado y arrastra opciones a él o usa **Mover dentro de**. Suelta una opción cerca del borde superior o inferior de una fila para colocarla encima o debajo de esa fila. Elige **Elegir una** para alternativas obligatorias o **Elegir hasta una** cuando el atuendo base funciona por sí solo. La línea bajo la lista indica cuándo una regla impediría guardar la organización.

**Sugerir organización** funciona en local. Agrupa las alternativas reconocibles y explica qué reglas vienen del autor. Revisa los grupos dudosos antes de guardar. Usa **Deshacer sugerencia** para volver al borrador anterior.

**Guardar ZIP** guarda la organización en el comentario del ZIP; sus archivos no cambian, así que las copias instaladas no muestran «Origen modificado». **Guardar organización** (RAR, 7Z) la guarda en la carpeta `Data` y nunca cambia el archivo comprimido; una copia renombrada o movida la conserva. **Restaurar la del autor** te deja ver el menú original y volver a guardarlo. Un atuendo instalado usa sus archivos actuales hasta que lo reinstales. Si una organización guardada ya no encaja (archivos añadidos con otro programa), se muestra la del autor con una nota; abre **Reorganizar paquete** y guarda para reemplazarla.

## Preajustes
> Guarda tu configuración como una lista, y cambia a ella o añádela más tarde.

En la página Instalados, pulsa el icono **Preajustes**. Escribe un nombre, elige **Atuendos extra**, **Reemplazos** o **Ambos** y pulsa **Guardar**. Un preajuste guarda todo lo que está activado de ese tipo.

### Qué contiene un preajuste
- Una lista, no copias: el lugar de cada mod en tus bibliotecas, sus opciones, su nombre de atuendo y su orden. La mayoría de los preajustes ocupan unos pocos KB.
- Solo se copian en él los mods que no están en tus bibliotecas: una copia manual, o un mod que eliminaste o moviste fuera del Manager. El preajuste marca cada copia con su tamaño.

### Cambiar o añadir
- **Cambiar a este** hace que el preajuste sea lo activo: sus mods se activan o se instalan y los demás se desactivan. Antes muestra lo que cambia. No se desinstala nada, y **Deshacer** recupera lo que estaba activado, en el mismo orden.
- **Añadir a lo activo** solo activa o instala lo que falta.

Un cambio solo afecta a los tipos que contiene el preajuste. Los demás mods de herramienta siguen activados salvo que marques la casilla de la pregunta; REFramework, Slotsloader y Native Core siempre se quedan, y también los atuendos que soltaste en la carpeta del juego o instalaste con **Instalar todas las variantes**. **En uso** marca el preajuste que está activado ahora. Los mods que no pueden volver se nombran, y el resto sigue adelante. Cierra SF6 antes de cambiar reemplazos.

### Editar un preajuste
Haz clic en la **×** junto a un mod para quitarlo, o usa **Añadir mods**, **Actualizar a lo activo** o **Renombrar**. Los cambios se guardan al momento, con **Deshacer**, y nunca cambian el juego. En la página Instalados, haz clic derecho en los mods seleccionados y elige **Añadir al preajuste**.

**Eliminar** quita un preajuste tras una pregunta. No se puede deshacer.

Los preajustes están en `reframework\.slotsloader-installer-presets`, en la carpeta del juego. Conserva esa carpeta si mueves el juego.

!! PREAJUSTES ANTIGUOS: Los preajustes guardados antes de la 1.0.8 son copias completas y muestran «copia completa» con su tamaño. Guarda un preajuste nuevo y elimina el antiguo para liberar espacio.

## Convertir RAR y 7Z a ZIP
> Haz que los mods RAR y 7Z se abran y se previsualicen tan rápido como los ZIP.

Los mods RAR y 7Z se leen con 7-Zip, así que uno grande tarda en mostrar su vista previa y sus opciones. **Ajustes → General → Convertir RAR a ZIP** los convierte en ZIP de una vez.

### Antes de empezar
La primera pregunta dice cuántos mods se convierten, el espacio que ocupan y qué se omite. Los ZIP necesitan más o menos el mismo espacio otra vez hasta que quites los originales. No pasa nada hasta que pulsas **Convertir**. Se omiten:
- Los mods que tiene instalados tu gestor de mods externo (conoce sus mods por el nombre de archivo). Desinstálalo antes allí para convertirlo.
- Un mod que tiene al lado un ZIP con el mismo nombre. Ese ZIP nunca se reemplaza.
- Un mod cuya ruta de ZIP sería demasiado larga (consulta [[A path is too long|Ruta demasiado larga]]).

### Durante la conversión
La ventana muestra el mod, su número, una barra de progreso y el tiempo restante. Cada mod recibe al lado un ZIP con el mismo nombre, con los mismos archivos y carpetas, cada uno comprobado con el original (tamaño y CRC). El ZIP conserva las fechas del original (el orden **Añadido** no cambia) y su organización de paquete guardada. **Cancelar** se detiene tras el mod que se está convirtiendo. Un mod que necesita contraseña, está dañado o no cabe en la unidad se omite y aparece con el motivo.

Los atuendos extra instalados y sus piezas añadidas, los reemplazos, las copias de Instalar todas las variantes, las recetas, los preajustes, un nombre escrito y el historial pasan todos al ZIP. No hace falta reinstalar nada.

### Los originales
**Mover originales a la papelera** pregunta una vez más y luego mueve los archivos RAR y 7Z de los mods convertidos a la papelera de reciclaje, sin eliminarlos nunca definitivamente. Si los conservas, cada mod aparece dos veces en la Biblioteca.

## Actualizaciones
> Cómo se mantienen al día el Manager y Slotsloader.

Al iniciarse y una vez al día, el Manager consulta GitHub por si hay un Manager nuevo o un Slotsloader aprobado. Cuando lo hay, un aviso abajo a la derecha dice qué trae, con **Actualizar**, **Novedades**, **Omitir esta versión** y ✕. No se instala nada hasta que pulsas **Actualizar**.

- **Actualización del Manager:** descarga la versión, comprueba su SHA-256, reemplaza los archivos del programa y se reinicia. Tus ajustes y registros de `Data` se mantienen. La versión anterior se conserva: con el Manager cerrado, ejecuta `& '.\Slotsloader Manager.exe' update-rollback` en PowerShell en su carpeta para recuperarla.
- **Actualización de Slotsloader:** se ofrece para un Slotsloader que instaló el Manager. Pasa por la comprobación y se instala sobre el anterior con la misma prioridad. Cierra antes SF6. Si se retira una aprobación, se ofrece **Volver atrás**; ✕ u **Omitir esta versión** cierra esa oferta hasta que se apruebe otra versión.
- **Actualización de Native Core:** se ofrece para un Native Core que instaló el Manager, cuando se aprueba uno más reciente.
- **Slotsloader instalado fuera del Manager:** **Instalar** en el aviso permite aplicar los ajustes del Manager. Con otro gestor de mods, desactiva antes su entrada de Slotsloader.

**Ajustes → Slotsloader** tiene **Buscar cada día**, **Incluir versiones de prueba** (versiones preliminares del Manager) y **Buscar ahora**, que también muestra una versión que omitiste o una oferta de **Volver atrás** que cerraste.

# Cuando algo falla

## No aparecen los atuendos extra
> Sigue esta lista en orden. Casi siempre falta una herramienta o el juego no se ha reiniciado.

### Revisa primero la página Instalados
Selecciona el atuendo. Su fila dice qué hizo Slotsloader con él:

- «Reinicia SF6 para cargarlo» o «Inicia SF6 para cargarlo»: Slotsloader crea los atuendos cuando se inicia SF6. Cierra SF6 del todo y vuelve a iniciarlo.
- «Cargado» con un número de atuendo: está en el juego. Busca ese número en la pantalla de selección de personaje.
- «Slotsloader no lo ha cargado»: Slotsloader lo omitió. Abre `SF6_CostumeLoader.log` en la carpeta del juego. Las líneas que empiezan por `WARN` o `ERROR` nombran el mod y el motivo.
- «Desactivado»: selecciónalo y pulsa **Activar atuendo**.
- «Resultado de Slotsloader ilegible»: inicia SF6 una vez más. Si sigue igual, pide ayuda y comparte el registro.

### Causas habituales
- Falta REFramework, está desactualizado o SF6 aún no se ha iniciado con él. Bajo **INSTALAR COMO** (modo Atuendo extra), un botón lo instala o lo actualiza, o una línea dice qué hacer: iniciar SF6 una vez, o instalar o actualizar REFramework en el gestor de mods externo que lo instaló.
- Slotsloader no está instalado: un botón debajo de **INSTALAR COMO** lo instala.
- Usaste **Engranaje → Restaurar → Quitar los mods de este Manager**. También quita el REFramework y el Slotsloader que instaló el Manager. **Deshacer** los recupera, pero solo mientras tu gestor de mods externo no tenga mods instalados. Si no, el botón bajo **INSTALAR COMO** los vuelve a instalar. Consulta [[Restore and undo#Undo|Deshacer]].
- Las ranuras creadas sobre el Atuendo 2, 3 o 4 solo se ven si tienes ese atuendo. Las ranuras del Atuendo 1 y de Drive Tech (C5) se ven siempre.
- Se eligió el **PERSONAJE** equivocado. El Manager no pasa un mod a otro luchador.
- Hay una variante desactivada. Un archivo comprimido con varias variantes que soltaste en `costume_mods` tiene una lista **VARIANTES** en sus detalles de la página Instalados.
- Un luchador tiene más de 100 atuendos. Los que pasan del 100 se omiten y aparecen en el registro.
- Los mods solo de colores, y los mods hechos solo de texturas sin modelo, no dan ningún atuendo. Cambian un atuendo original, que es lo que hace **Reemplazar original**.
- «Faltan texturas»: haz lo que dice el Informe: marca una opción, instala su mod principal o vuelve a instalar el mod.
- El Manager dice «Las partes no encajan»: el modelo y su archivo de material no son del mismo atuendo. El Informe dice qué parte es y qué hacer: marca una opción que nombra, o desinstala primero el otro mod de ese atuendo.

## El juego no se inicia o se queda en negro
> Empieza por la solución más pequeña que se pueda deshacer y ve más allá solo si hace falta.

### Paso 1: quitar los mods de este Manager
**Engranaje → Restaurar → Quitar los mods de este Manager** saca todos los reemplazos y mods de herramienta que instaló el Manager y restaura los archivos originales. **Deshacer** en la barra de estado los vuelve a poner todos. Si ahora SF6 se inicia, pulsa **Deshacer** y, en la página Instalados, desactiva los reemplazos de uno en uno con **Desactivar** hasta encontrar el que lo rompe. Cada Desactivar tiene su propio Deshacer.

Deja el Manager abierto y no hagas ningún otro cambio antes de pulsar Deshacer: el Deshacer termina con tu siguiente cambio o al cerrar el Manager. Mientras tu gestor de mods externo tenga mods instalados, Deshacer espera («Aún no se puede deshacer: …»).

Esto también quita REFramework y Slotsloader si los instaló el Manager, así que los atuendos extra no cargan hasta que pulses **Deshacer**.

### Sospechosos habituales
- Un mod PAK hecho para una versión anterior del juego puede impedir que SF6 se inicie. Al desinstalarlo, el juego vuelve a estar como antes.
- Una fila **PAK sobrante** en la página Instalados: un PAK de parche que ningún gestor de mods incluye y que SF6 sigue cargando. Consulta [[Leftover PAKs|PAK sobrantes]].
- Una fila **Archivos sobrantes**: archivos sueltos en `natives` que ningún gestor de mods incluye. Consulta [[Leftover files|Archivos sobrantes]].
- Un número que falta en los PAK de parche (`re_chunk_000.pak.patch_NNN.pak`) puede dejar el juego en una pantalla negra. El Manager rellena ese hueco con un marcador vacío al iniciarse y al actualizar, mientras SF6 y el gestor de mods externo están cerrados, y lo indica en la línea de estado.
- Si la carga se atasca en la pantalla de selección de personaje, la causa puede ser un atuendo extra. Selecciónalo en la página Instalados y pulsa **Informe** para comprobar sus archivos instalados y el último resultado de Slotsloader, o **Desactivar atuendo** para probar sin él. Revisa `SF6_CostumeLoader.log` en la carpeta del juego por si hay advertencias del cargador.
- SF6 se acaba de actualizar: consulta primero [[After an SF6 update|Tras una actualización de SF6]].

### Paso 2: limpiar los archivos del juego
**Engranaje → Restaurar → Limpiar los archivos del juego** deja limpia la carpeta del juego y conserva tus mods. Consulta [[Clean up game files|Limpiar los archivos del juego]]. Si SF6 se inicia después, reactiva tus mods y revísalos uno a uno.

### Paso 3: dejar el juego sin mods
Si sigue sin iniciarse, **Engranaje → Restaurar → Dejar el juego sin mods** quita todos los mods (también los de tu gestor de mods externo), todos los PAK de parche y la carpeta `natives`. Los atuendos extra se quedan, y también REFramework y Slotsloader si los instaló el Manager. Un REFramework o Slotsloader que instaló tu gestor de mods externo se va con sus mods; vuelve a instalarlos con el botón bajo **INSTALAR COMO**. No tiene Deshacer. Consulta [[Restore and undo#Restore game to vanilla|Dejar el juego sin mods]].

### Paso 4: verificar los archivos del juego
Si el Manager dice que algunas entradas del juego «no se pudieron demostrar», o el juego sigue fallando, verifica los archivos de SF6 en Steam. Después, pulsa **Reaplicar** para volver a aplicar tus reemplazos.

## Tras una actualización de SF6
> Reaplica tus reemplazos cuando cambien los archivos del juego.

Una actualización de SF6 o una comprobación de archivos de Steam vuelve a poner los archivos originales del juego, así que tus reemplazos dejan de verse en el juego. Los atuendos extra funcionan de otra forma: Slotsloader regenera sus datos a partir de los archivos del propio juego en el siguiente inicio.

### Qué verás
- La página Instalados muestra un aviso: «Los archivos del juego han cambiado. Reaplica tus reemplazos» o «SF6 se actualizó después de aplicar tus reemplazos. Haz una comprobación.»
- Las demás páginas muestran el mismo aviso abajo a la derecha, con **Reaplicar**, **Ver detalles** y ✕. ✕ lo oculta hasta que cambie otra cosa.
- **Iniciar SF6** te avisa antes. Vuelve a pulsarlo antes de 15 segundos para iniciarlo igualmente.

### Qué hacer
- Cierra SF6. Mientras está abierto, el aviso dice «Cierra SF6 para reaplicar tus reemplazos…». Con el método PAK, cierra también tu gestor de mods externo.
- Pulsa **Reaplicar**. Vuelve a copiar tus reemplazos en los archivos del juego.
- No se reaplica nada hasta que pulsas.
- Si un mod se ve mal tras la actualización, ábrelo en la Biblioteca con **Reemplazar original**: la [[Replace original#The Report|comprobación]] vuelve a hacerse con los archivos nuevos del juego.

### Otros avisos
- «Invalidadas por otra herramienta: N entradas del juego» con **Reparar**: se quedaron invalidadas entradas del juego que no son de ningún mod instalado. **Reparar** restaura las que puede demostrar. Para el resto, verifica los archivos de SF6 en Steam.
- Cambios de personaje rotos por la actualización: reinstala el mod afectado para aplicar la [[Automatic fixes#Character-swap repair|reparación de cambios de personaje]].
- El juego no se inicia tras la actualización: consulta [[Game won't start or a black screen|El juego no se inicia o se queda en negro]].

## Reemplazar original está desactivado
> Por qué el Manager no reemplaza archivos ahora mismo y cómo volver a activarlo.

### Tu gestor de mods externo tiene mods instalados
Un aviso en la parte superior dice **Reemplazar original está desactivado** mientras tenga mods instalados, con **Migrar mods aquí**; el pie también lo dice. El Informe añade «…así que aquí solo se instalan Atuendo extra, Slotsloader, Native Core y REFramework».

Así se evita que dos gestores cambien los mismos archivos del juego. Mientras dure:

- Los atuendos extra, Slotsloader y REFramework se siguen instalando. El REFramework que instaló tu gestor de mods se actualiza allí.
- Reemplazar original, los mods PAK y los demás mods de herramienta esperan. También activar, mover y **Reaplicar**.
- Desactivar, desinstalar y **Quitar los mods de este Manager** siguen funcionando con los mods propios del Manager, pero el Deshacer de Quitar los mods de este Manager espera hasta que la lista de ese gestor esté vacía.

Para volver a activarlo, desinstala todos los mods de tu gestor de mods externo. El Manager no los desinstala uno a uno (solo **Dejar el juego sin mods** los quita todos). Cuando la lista de ese gestor esté vacía, Reemplazar original vuelve solo. Si después un mod sigue viéndose en el juego, consulta [[Leftover PAKs|PAK sobrantes]]. O tráelos aquí: [[Using it with your mod manager#Moving everything to the Manager|Pasarlo todo al Manager]].

### Tu gestor de mods externo está abierto
La cabecera muestra «● Gestor de mods abierto». Mientras tus reemplazos usen el método PAK, las instalaciones PAK y cualquier cambio en la página Instalados esperan: «Cierra antes el gestor de mods externo: con el método PAK, las dos aplicaciones editan el mismo PAK». Los atuendos extra, los reemplazos con archivos sueltos y las instalaciones nuevas de mods de herramienta siguen adelante. Ciérralo e inténtalo de nuevo.

### SF6 está abierto
La cabecera muestra «● Juego en marcha». En el modo Reemplazar original, el pie dice «Cierra SF6 para instalar»: los reemplazos y los mods de herramienta esperan hasta que SF6 se cierre, salvo los cambios de archivos sueltos en la carpeta `natives`. Los atuendos extra y las elecciones de variantes se pueden cambiar con el juego abierto; se cargan en el siguiente inicio.

## PAK sobrantes
> PAK de parche que ningún gestor de mods incluye y cómo quitarlos con seguridad.

Un PAK de parche es un archivo llamado `re_chunk_000.pak.patch_NNN.pak` en la carpeta del juego, y SF6 los carga todos. A veces uno se queda atrás después de desinstalarlo todo en tu gestor de mods externo, así que el mod «desinstalado» sigue viéndose en el juego.

### Cómo detectarlo
La página Instalados muestra cada uno como **PAK sobrante**, con «que ningún gestor de mods incluye», su tamaño y su nombre de archivo. Las filas sobrantes se quedan arriba de la lista, con cualquier filtro y orden.

### Quitarlo
- Cierra SF6 y tu gestor de mods externo.
- Selecciona la fila y pulsa **Quitar PAK**. No hay pregunta: basta con el clic.
- El estado dice «✓ PAK sobrante … quitado» con **Deshacer**.
- Si hay un PAK de parche con un número mayor, un marcador vacío mantiene el número del PAK quitado para que los PAK posteriores sigan cargando. Los demás PAK nunca se renumeran.

### Deshacer
**Deshacer** vuelve a poner el PAK mientras su número siga libre u ocupado por el marcador. Si otro PAK ha tomado ese número entretanto, no puede volver. Cuando el Deshacer termina sin usarse (tu siguiente cambio o al cerrar el Manager), el PAK quitado va a la papelera de reciclaje. Si la papelera no lo admite (una unidad sin papelera o un archivo demasiado grande para ella), se elimina.

!! COMPRUEBA ANTES: Un PAK que copiaste a mano en la carpeta del juego se ve exactamente igual. No se quita nada sin tu clic, así que quita solo los PAK que no quieras.

Los PAK sobrantes solo se buscan cuando el Manager encuentra tu gestor de mods externo, a través de su carpeta `Mods` en tus **Bibliotecas de mods**. Si no lo encuentra, o no puede leer su lista, nada cuenta como sobrante.

## Archivos sobrantes
> Archivos sueltos en la carpeta natives del juego que ningún gestor de mods incluye y cómo quitarlos.

Archivos de la carpeta `natives` del juego que no incluyen ni este Manager ni tu gestor de mods externo: quedaron cuando una desinstalación allí se dejó algunos, o se añadieron a mano. SF6 lee un archivo así donde otra herramienta desactivó la copia propia del juego, y Slotsloader fuera del modo Manager los muestra como atuendos de un mod llamado natives.

La página Instalados los muestra todos en una sola fila **Archivos sobrantes** arriba de la lista, con cuántos hay, su tamaño y sus carpetas.

- Cierra SF6 y tu gestor de mods externo, selecciona la fila y pulsa **Quitar archivos**. El estado ofrece **Deshacer**; cuando el Deshacer termina, los archivos van a la papelera de reciclaje.
- Un archivo que puede sustituir a un archivo del juego que otra herramienta desactivó se queda hasta que **Reparar** en el aviso restaure esa entrada del juego. Quitarlo antes dejaría a SF6 sin el archivo.
- Los archivos que añadiste a mano se ven igual, así que quítalos solo si no los quieres. Como los PAK sobrantes, solo se buscan cuando el Manager encuentra tu gestor de mods externo.

Para quitar de una vez todos los PAK de parche y toda la carpeta `natives`, usa [[Clean up game files|Limpiar los archivos del juego]].

## Limpiar los archivos del juego
> Una carpeta del juego limpia que conserva tus mods: vuelven con un clic.

**Engranaje → Restaurar → Limpiar los archivos del juego**, con SF6 y tu gestor de mods externo cerrados:
1. Tus mods de atuendos se desactivan, como hace **Desactivar mods de atuendos**, y también los mods de herramienta con archivos en `natives`.
2. Se restauran las entradas del juego que otra herramienta dejó invalidadas.
3. Todos los PAK de parche (`re_chunk_000.pak.patch_NNN.pak`) y la carpeta `natives` van a la papelera de reciclaje, también los PAK de Slotsloader: los vuelve a crear cuando SF6 arranca con tus mods activados.

El `re_chunk_000.pak` del juego y las carpetas `dlc` y `pdlc` se quedan, igual que REFramework, tus atuendos extra y tu biblioteca. Una carpeta enlazada dentro de `natives` también se queda, y no se toca aquello a lo que apunta. Primero una sola pregunta enumera lo que se va. Si la papelera de reciclaje no puede recibir los archivos, lo indica: se eliminan definitivamente.

Después, pulsa **Reactivar mods** en el aviso: tus mods se vuelven a instalar y Slotsloader rehace sus PAK en el siguiente inicio. Un mod PAK cuyo número de parche ocupó otro PAK mientras tanto pasa al siguiente número libre.

No se inicia mientras tu gestor de mods externo siga incluyendo mods (desinstálalos antes allí; sus archivos están en los mismos sitios), mientras haya una migración desde otro gestor de mods en curso, ni mientras una entrada del juego esté invalidada y nada demuestre su valor (verifica antes los archivos de SF6 en Steam).

## Los mods RAR o 7Z no se abren
> Cómo encuentra el Manager 7-Zip y qué hacer cuando un archivo comprimido no se puede leer.

Los archivos ZIP y las carpetas funcionan sin 7-Zip. Los archivos RAR y 7Z se leen con 7-Zip. Si no está instalado, la Biblioteca muestra un botón **Instalar 7-Zip**: un clic descarga la copia propia del Manager en su carpeta `7-Zip`. **Instalar dependencias** en Ajustes también lo instala, o puedes instalar 7-Zip por tu cuenta.

### Qué 7-Zip se usa
**Ajustes → General → 7-Zip (RAR y 7Z)** puede quedarse vacío («Automático»). Deja el ratón sobre su título para ver qué 7-Zip se ejecuta; debajo solo aparece una línea cuando no se puede usar ninguno:

- Una ruta que elijas tú siempre va primero.
- Después, 7-Zip instalado con su instalador, encontrado por su entrada del registro o por `Program Files\7-Zip` («Usando tu 7-Zip instalado»). Para una copia portable, elígela en Ajustes.
- Un 7-Zip instalado más antiguo que la copia del Manager le cede el paso, porque los 7-Zip anteriores a la 15.06 no pueden abrir archivos RAR5.
- Si no, la copia propia del Manager («Usando el 7-Zip propio del Manager»).

### Mensajes de error
- «Los mods RAR y 7Z necesitan 7-Zip y no hay ninguno instalado…»: haz clic en **Instalar 7-Zip** en la Biblioteca. Si la descarga falla, el mensaje dice por qué: revisa tu conexión y vuelve a hacer clic, o instala 7-Zip por tu cuenta.
- «No se encuentra en esa ruta · vacía el campo para buscar 7-Zip automáticamente»: la ruta de Ajustes es incorrecta. Vacía el campo.
- «Los datos comprimidos del ZIP están dañados…» o un tamaño que no coincide: la descarga está dañada. Vuelve a descargar el mod.

### Otros casos
- Un archivo comprimido que necesita contraseña no se puede abrir. Extráelo tú y pon la carpeta en una de tus bibliotecas de mods.
- Mientras se lee la biblioteca, una fila muestra **Leyendo…**. Busca `is:unreadable` para ver los mods que el Manager no pudo leer.
- Los mods RAR y 7Z se abren despacio: conviértelos una vez con [[Convert RAR and 7Z to ZIP|Convertir RAR y 7Z a ZIP]].

## Ruta demasiado larga
> Windows limita las rutas de archivo a 259 caracteres hasta que se activan las rutas largas.

Un mod con carpetas profundas, en una carpeta del juego que también es profunda, puede necesitar una ruta más larga durante la instalación: el Manager descomprime los archivos RAR y 7Z junto al juego, conservando los nombres de carpeta del propio mod. Windows rechaza esa ruta salvo que las rutas largas estén activadas para todo el PC. El Manager ya está preparado para usarlas; a Windows solo le falta el interruptor.

La instalación se detiene entonces antes de cambiar nada, con «Esta ruta es demasiado larga para Windows (… caracteres; el límite es 259 mientras las rutas largas de Windows estén desactivadas)» y la ruta.

### Activar las rutas largas
- Windows 11: **Configuración → Sistema → Avanzado → Habilitar rutas de acceso largas**.
- O, en el Símbolo del sistema o PowerShell abiertos como administrador: `reg add HKLM\SYSTEM\CurrentControlSet\Control\FileSystem /v LongPathsEnabled /t REG_DWORD /d 1 /f`
- Cierra el Manager, vuelve a abrirlo y vuelve a instalar.

### Sin rutas largas
- Acorta los nombres de carpeta del mod: extrae el archivo comprimido, cambia el nombre de sus carpetas largas (deja como están las carpetas `natives`) y pon la carpeta en una de tus bibliotecas de mods.
- También ayuda tener el juego en una carpeta más corta, como una biblioteca de Steam en la raíz de una unidad en lugar de dentro de `Program Files (x86)`.

## Restaurar y deshacer
> Qué hace cada opción de deshacer y restaurar, de la más ligera al restablecimiento completo.

### Deshacer
Muchas acciones se aplican al instante y muestran **Deshacer** en la barra de estado: **Desactivar** y **Activar** un reemplazo o mod de herramienta, **Subir** y **Bajar**, **Quitar los mods de este Manager**, cambiar el método de reemplazo, activar o desactivar el cargador de archivos sueltos, **Quitar PAK** y activar o desactivar una variante. Un Deshacer dura hasta tu siguiente cambio o hasta que cierres el Manager. Si aún no se puede ejecutar, dice por qué y se queda.

**Desinstalar no tiene Deshacer.** No guarda ninguna copia, así que reinstala el mod desde la Biblioteca. Un atuendo o reemplazo sin origen en una biblioteca (una copia manual) va en cambio a la papelera de reciclaje. Si la papelera no lo admite, un atuendo sigue instalado y los archivos de un reemplazo se eliminan; la línea de estado dice cuál de los dos. Eliminar un mod en la Biblioteca también lo mueve a la papelera de reciclaje.

### Quitar los mods de este Manager
**Engranaje → Restaurar → Quitar los mods de este Manager** quita todos los reemplazos y mods de herramienta que instaló el Manager y restaura los archivos originales. Eso incluye REFramework y Slotsloader si los instaló el Manager, así que los atuendos extra dejan de cargar hasta que pulses **Deshacer**, que lo vuelve a poner todo. Deshacer espera mientras tu gestor de mods externo tenga mods instalados y termina con tu siguiente cambio, así que antes se guardan tus reemplazos activados como preajuste. Tus atuendos extra y los mods de tu gestor de mods externo no se tocan. La misma acción es **Restaurar originales** en el aviso de la página Instalados y en **Ajustes → Archivos del juego y reemplazos**.

### Dejar el juego sin mods
**Engranaje → Restaurar → Dejar el juego sin mods** pregunta antes y no tiene Deshacer. Cierra antes SF6 y tu gestor de mods externo. Quita:

- todos los mods que instaló este Manager, salvo su REFramework, Slotsloader y Native Core;
- todos los mods que instaló tu gestor de mods externo (se vacía su lista);
- todos los PAK de parche (`re_chunk_000.pak.patch_NNN.pak`) y la carpeta `natives`.

Después restaura las entradas del juego que invalidaron los mods. Tus atuendos extra se quedan, y tus mods siguen en tus bibliotecas para reinstalarlos. Un REFramework o Slotsloader que instaló tu gestor de mods externo se quita con sus mods, así que los atuendos extra necesitan que se vuelvan a instalar.

!! SIN DESHACER: Dejar el juego sin mods no se puede deshacer. Prueba antes [[Restore and undo#Remove this Manager's mods|Quitar los mods de este Manager]].

### Cuando otra herramienta cambió un archivo
Si otra herramienta reemplazó o eliminó un archivo que instaló el Manager, al desinstalar o restaurar aparece «Archivos del juego modificados por otra herramienta». **Restaurar original** recupera el archivo del juego, **Conservar el archivo actual** deja el archivo de la otra herramienta y **Cancelar** no cambia nada.

Los datos propios de un mod de herramienta no entran aquí. Los archivos que un mod incluye en `reframework/data` son los ajustes y datos guardados de ese mod, y el mod puede reescribirlos mientras SF6 está abierto. El Manager los deja como los escribió el mod: sin aviso, y **Reaplicar** los conserva. Desinstalar o desactivar el mod los quita con él. Si falta alguno, **Reaplicar** lo vuelve a poner.

Para cualquier otro archivo modificado de un mod de herramienta que quieras dejar como está (un script que editaste, por ejemplo), pulsa **Conservar cambios** en el aviso «Los archivos del juego han cambiado». El Manager deja entonces ese archivo en paz: sin aviso, y **Reaplicar** lo conserva. Sigue siendo un archivo del mod, así que desinstalar o desactivar el mod lo quita, y una actualización que incluya una versión nueva lo reemplaza. **Deshacer** vuelve a avisar de él. **Conservar cambios** no se ofrece para los archivos del juego reemplazados (`natives`) ni para los archivos de Slotsloader: ahí, un cambio significa que otra herramienta se quedó con el archivo, y lo decide **Reaplicar** o desinstalar.

# Referencia

## Archivos y carpetas
> Dónde guarda el Manager sus datos y qué pone en la carpeta del juego.

### La carpeta del Manager
- `Slotsloader Manager.exe`, con su `.exe.config` al lado, y `README.md`.
- `7-Zip`: la copia de 7-Zip que se usa para los archivos RAR y 7Z.
- `Slotsloader`: la versión de Slotsloader que instala el Manager, para poder instalarlo sin conexión.
- `Data`: tus ajustes y registros (más abajo). Consérvala al actualizar.

Puedes mover o cambiar el nombre de la carpeta entera, `Data` incluida, con el Manager cerrado. Nunca muevas `Data` por separado.

### La carpeta Data
Ábrela con **Ajustes → General → Abrir carpeta Data**.

- `settings.json` (carpeta del juego, 7-Zip, bibliotecas de mods), `view-settings.json` (ventana y filtros elegidos) y `replace-settings.json` (ajustes de reemplazo).
- `log.txt`: el registro del Manager. Compártelo cuando pidas ayuda.
- `history.jsonl`: la cronología de la página Historial.
- `replace-state.json` y `replace-store`: tus reemplazos instalados y sus copias guardadas. El almacén se puede mover en **Ajustes → Archivos del juego y reemplazos**.
- `replace-backups` y `pak-backups`: los archivos originales del juego y las tablas de PAK que restaura la desinstalación.
- `downloads`, `leftover-paks`, `leftover-files`, `pak-repairs`, `portraits` y `updates`: descargas, PAK y archivos sobrantes quitados que se guardan para Deshacer, registros de reparaciones, retratos de luchadores y la versión anterior tras una actualización.

### En la carpeta del juego
- `reframework\costume_mods\<Character>\<Outfit name>`: atuendos extra. Los desactivados esperan en `reframework\.slotsloader-installer-disabled`.
- `reframework\.slotsloader-installer-presets`: tus preajustes.
- `reframework\data\SF6_Costumes_Data`: los datos de Slotsloader, incluidos `outfits.json`, `variants.json` y `variant_choices.json`.
- `natives`: archivos sueltos reemplazados.
- `re_chunk_000.pak.patch_NNN.pak`: PAK de parche de mods PAK, el PAK de atuendos de Slotsloader y otras herramientas. SF6 los lee por orden de número y se detiene en el primer número que falta.
- `dinput8.dll` (REFramework) y `amd_ags_x64.dll` (Slotsloader). Los archivos que reemplazan se guardan como copia de seguridad y se restauran al desinstalar.
- `SF6_CostumeLoader.log`: el registro de Slotsloader.

## Línea de comandos
> Comprueba y gestiona mods sin abrir la ventana.

`Slotsloader CLI.exe` no viene en la descarga: compílalo desde el código fuente en GitHub (`build.ps1`) y ponlo junto al Manager. Usa la misma carpeta `Data`, los mismos ajustes y las mismas comprobaciones de seguridad. Ejecútalo desde PowerShell en la carpeta del Manager, por ejemplo `& '.\Slotsloader CLI.exe' replace-status`. La guía completa es `docs/CLI.md` en el código fuente.

### Comandos útiles
- `list-options <mod>`: los ID de opción del mod, los valores predeterminados y el número de archivos.
- `test-mod <mod>`: comprueba la selección de un mod sin instalar nada. Sin `--select` usa las opciones predeterminadas del mod; elige las opciones de un paquete con `--select <ID>`.
- `replace-status`: archivos del juego, reemplazos instalados, PAK de parche (sobrantes incluidos) y cualquier problema. No cambia nada.
- `replace-plan <mod>`: la comprobación de Reemplazar original.
- `replace-install <mod>` y `replace-uninstall <name>`: instala o desinstala un reemplazo.
- `replace-reapply`: lo mismo que **Reaplicar** tras una actualización de SF6.
- `replace-restore-all --yes`: lo mismo que **Quitar los mods de este Manager**, pero sin Deshacer.
- `replace-vanilla --yes`: lo mismo que [[Restore and undo#Restore game to vanilla|Dejar el juego sin mods]].
- `pak-repair`: muestra las entradas del juego que otra herramienta dejó invalidadas; añade `--yes` para reparar las demostradas.
- `variants`: muestra las variantes de los archivos comprimidos que soltaste en `costume_mods`; `--set` activa o desactiva una.
- `update-check` y `update-rollback`: buscan actualizaciones o vuelven a la versión anterior a la última actualización.

`--game <folder>` elige la carpeta del juego; sin él se usa la de Ajustes. El código de salida 0 significa éxito; 1, rechazado o fallido (se muestra el motivo); 2, argumentos no válidos.

## Obtener ayuda
> Dónde preguntar y qué enviar para que puedan ayudarte rápido.

### Pregunta en Discord
**Ajustes → Acerca de → Discord** (en **Comunidad y soporte**) abre la invitación. El icono de Discord al final de la barra de estado, a la derecha, hace lo mismo. La tarjeta **Código fuente** lleva a la página de GitHub, donde puedes informar de problemas.

### Qué compartir
- Qué hiciste, qué esperabas y el enlace de descarga del mod.
- El registro del Manager, `Data\log.txt` (**Ajustes → General → Abrir carpeta Data**).
- Para los atuendos extra, el registro de Slotsloader: `SF6_CostumeLoader.log` en la carpeta del juego. Las líneas que empiezan por `WARN` o `ERROR`, y las líneas `check:`, muestran lo que encontró y reparó.
- Para un reemplazo, el Informe (pulsa **Informe**) o una captura de pantalla.
- Para un aviso de la página Instalados, haz clic en su texto para ver todos los detalles. Ctrl+C los copia.

Antes de publicar, quita de las rutas cualquier dato personal, como tu nombre de usuario de Windows.
