# Anomalías — mod de Geode para Geometry Dash

Los niveles principales (de **Stereo Madness** a **Dash**) aparecen corruptos. En cada intento hay
**7 zonas al azar** tapadas por un muro de pinchos imposible. Tienes que devolverlas a su estado original… si te acuerdas de cómo eran.

## Cómo se juega

1. Al acercarte a una zona corrupta (velo rojo con un `?`), el nivel **se congela**.
2. Aparecen 3 tarjetas con miniaturas de esa zona. **Solo una es la original**; las otras tienen pinchos de más o de menos, orbes de otro color, portales cambiados, bloques movidos…
3. Elige con un clic o con las teclas `1`, `2`, `3`, antes de que se acabe el tiempo.
   - **Aciertas:** la zona se restaura, hay una cuenta atrás de 3 y sigues.
   - **Fallas o se acaba el tiempo:** se te enseña cuál era la original… y pierdes.

Además:

- **Escáner `[Q]`:** descarta una versión falsa. Solo uno por intento.
- **Rachas y puntos:** acertar rápido y seguido multiplica los puntos. Al acabar recibes un rango: S, A, B o C.
- **Práctica:** al volver a un checkpoint se conserva lo que ya habías restaurado.

En los ajustes del mod puedes cambiar el número de anomalías, las opciones, el tiempo y la dificultad.
El **modo seguro** (activado) evita que se guarde progreso mientras juegas con anomalías.

## Requisitos

- Windows, Geometry Dash **2.2091** (la última revisión de la 2.209)
- Geode **6.1.0** o superior

## Compilar con GitHub Actions

1. Crea un repositorio vacío en GitHub.
2. Descomprime el proyecto y sube **todo** su contenido, incluida la carpeta oculta `.github`:

   ```bash
   git init
   git add .
   git commit -m "Primera versión"
   git branch -M main
   git remote add origin https://github.com/TU_USUARIO/TU_REPO.git
   git push -u origin main
   ```

3. Abre la pestaña **Actions** y espera a que termine "Compilar mod".
4. Entra en esa ejecución, baja hasta **Artifacts** y descarga `Anomalias`.
5. Dentro del zip está el archivo `.geode`. Cópialo en la carpeta `geode/mods` de Geometry Dash y reinicia el juego.

## Antes de publicarlo

Cambia `developer` e `id` en `mod.json` (ahora son `TuNombre` y `tunombre.anomalias`).

## Código

| Archivo | Qué hace |
|---|---|
| `src/LevelGen.cpp` | Lee el nivel, elige las zonas y crea las versiones falsas |
| `src/ChoiceLayer.cpp` | La pantalla para elegir: tarjetas, tiempo y escáner |
| `src/main.cpp` | Conecta todo con el juego |
