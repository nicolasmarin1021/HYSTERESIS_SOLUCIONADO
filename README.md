# Trafo JA

Plugin VST3 para Windows que simula un transformador de audio con histéresis: satura los graves como el núcleo de un transformador real. Está hecho en C++ con JUCE 8.

![Ventana del plugin](imagenes/ventana.png)

## Instalar

1. Descarga este repositorio (**Code → Download ZIP**) y descomprímelo.
2. Copia la carpeta `Trafo JA.vst3` completa en `C:\Program Files\Common Files\VST3`.
3. Busca plugins nuevos en tu programa de audio.

Necesita Windows de 64 bits. Se probó en REAPER 7.73.

## Usar

- **Entrada** decide cuánto satura. Con **Compensar nivel** encendido, el volumen no sube.
- El efecto se nota sobre todo en los graves: bajo, bombo, sintetizador.
- 0 dBFS equivale a 5 V en el transformador.
- **Recorte** (el amplificador antes del transformador) y **Asimetría** (armónicos pares) vienen apagados.

| Sobremuestreo | Latencia a 48 kHz | Uso de un núcleo, en estéreo |
|---|---|---|
| 1x | 0 muestras | 0,5 % |
| 2x | 49 muestras | 1,2 % |
| 4x | 61 muestras | 2,4 % |
| 8x | 65 muestras | 4,3 % |

Medido en un Intel i5-12500H.

## Compilar

Hace falta Visual Studio con «Desarrollo para el escritorio con C++» y JUCE 8. Pon la carpeta `JUCE` junto a `compilar.bat` y haz doble clic en `compilar.bat`: compila, corre las pruebas y deja el plugin en esta carpeta.

Si JUCE está en otro sitio, indica la ruta o escríbela en un archivo `ruta_juce.txt` junto a `compilar.bat`:

```
compilar.bat "C:\ruta\a\JUCE"
```

| Carpeta | Contenido |
|---|---|
| `cpp/nucleo` | El modelo, sin dependencias |
| `cpp/plugin` | El plugin en JUCE |
| `cpp/pruebas` | Pruebas del modelo y del plugin compilado |
| `cpp/identificacion` | Programa que ajusta los parámetros a una medición |

## De dónde sale el modelo

- Nicolas Marin Ruiz, «Simulación computacional de componentes no lineales de sistemas de preamplificación de audio», Universidad de San Buenaventura, Medellín, 2024. El modelo del plugin parte de esta tesis, con las ecuaciones corregidas.
- M. Holters y U. Zölzer, «Circuit simulation with inductors and transformers based on the Jiles-Atherton model of magnetization», DAFx-16, 2016.

Las 16 incógnitas por muestra del modelo original se reducen a una, y por eso corre en tiempo real. No es una copia medida de un equipo concreto.

## Licencia

El plugin usa JUCE 8. Para distribuirlo hay que publicar el código con licencia AGPLv3 o tener una licencia comercial de JUCE.
