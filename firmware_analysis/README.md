# firmware_analysis

Este directorio contiene el material de análisis del firmware original. **No se
distribuye** con el componente: el firmware es propietario y el dump debe conservarse
íntegro en el entorno privado de análisis.

## Contenido local (no versionado)

| Ruta | Contenido |
|---|---|
| `original/levoit_full_flash.bin` | Dump completo de 4 MiB, intacto. SHA-256 `5fdd9e27…` |
| `extracted/` | Particiones extraídas (`ota_0`, `ota_1`, `nvs`, `usercfg`, `historydata`, `log`, …) |
| `disassembly/` | ELF Xtensa reconstruido, `irom.bin`, `iram.bin`, desensamblados con `objdump` |
| `decompiled/` | Salida de Ghidra (no fiable: el decompilador Xtensa no funciona con este firmware) |
| `reports/` | `functions.txt`, `strings.txt` y otros informes derivados |

### Exportación del proyecto REA/Ghidra

El proyecto Ghidra se ha exportado en privado a:

- `firmware_analysis/reports/ghidra_project_Levoit_20261201.zip` (7.1 MB)
- SHA-256: `11fd9404df9b24e76ad715e024e9c03297d68c6cb678e4d3117b951a87a7e0b6`

No se incluye en el ZIP público ni en el repositorio: contiene el firmware
propietario y el análisis derivado.

## Reglas

- **No modificar** `original/levoit_full_flash.bin`.
- **No incluir** binarios del firmware en el ZIP público ni en el repositorio Gitea
  público.
- Las herramientas de análisis (`tools/firmware_analyzer.py`, `tools/xtensa_scan.py`)
  sí se distribuyen; los binarios que analizan, no.
- Los informes derivados (`functions.txt`, `strings.txt`) pueden contener cadenas
  propietarias; se mantienen en privado.

## Reproducir el análisis

```bash
cd /root/levoit
python3 tools/firmware_analyzer.py partitions firmware_analysis/original/levoit_full_flash.bin
python3 tools/firmware_analyzer.py extract firmware_analysis/original/levoit_full_flash.bin firmware_analysis/extracted
python3 tools/firmware_analyzer.py segments firmware_analysis/extracted/ota_1.bin
```

Ver `docs/firmware_analysis.md` para los resultados y `PROGRESS.md` para el estado.
