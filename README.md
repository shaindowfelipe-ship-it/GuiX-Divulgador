# GuiX Divulgador (GTASPAM)

Aplicativo Windows para automação de divulgação no GTA V.

## Build

Abra `build.bat` em um ambiente com Visual Studio C++ Build Tools instalado. O executável gerado é `gtaspam.exe`.

## Atualizações automáticas

O aplicativo consulta as GitHub Releases deste repositório ao iniciar. Para publicar uma atualização, crie uma Release com uma tag semântica (por exemplo `v1.0.1`) e anexe o executável compilado com o nome exato `gtaspam.exe`.

O atualizador preserva `GuiXDivulgador.ini` e solicita confirmação antes de baixar e instalar.
