# Publicar uma versão estável

O canal estável fica no repositório público `KizuriStudio/releases`. O repositório `caligo-modeler` continua apenas com o build automático de desenvolvimento na release `dev`.

## Assinatura

As versões estáveis são assinadas com a chave de produção `caligo-release.keystore`, guardada no cofre privado da Kizuri Studio. O workflow `.github/workflows/release.yml` recebe a chave e as senhas pelos secrets do repositório:

- `CALIGO_KEYSTORE_B64`
- `CALIGO_KEYSTORE_PASSWORD`
- `CALIGO_KEY_ALIAS`
- `CALIGO_KEY_PASSWORD`

O build de desenvolvimento continua usando `keystore/debug.keystore`. A chave de produção nunca é commitada no repositório público.

## Passos

1. Atualize a documentação, o README e os textos da versão. A versão de desenvolvimento no `main` continua com sufixo `-dev`.
2. Faça commit e push no `main` e confira o CI verde.
3. Crie e envie a tag da versão, por exemplo `v1.0.0`. O workflow `Release` calcula o `versionCode` como `MAJOR * 10000 + MINOR * 100 + PATCH` (para `1.0.0`, `10000`), compila o APK release com a chave de produção, confere a assinatura com `apksigner` e publica o artefato `CaligoModeler-1.0.0`.
4. Baixe o artefato do run da tag e confira o `sha256.txt`.
5. No repositório `KizuriStudio/releases`, crie a release `v1.0.0` com o arquivo `CaligoModeler.apk` e atualize `latest.json` no `main` com `versionCode`, `versionName`, `apkUrl`, `sha256` e `notes`. O link do APK fica `https://github.com/KizuriStudio/releases/releases/download/v1.0.0/CaligoModeler.apk` e o manifesto fica em `https://raw.githubusercontent.com/KizuriStudio/releases/main/latest.json`.
6. Confira que o link do APK responde 200 e que o `sha256` bate com o arquivo baixado.
7. Anuncie apenas a versão estável no canal `🎉・lançamentos` do Discord, com o link da release central. Não divulgue o repositório de código nem builds de desenvolvimento.

## Formato do latest.json

```json
{
  "versionCode": 10000,
  "versionName": "1.0.0",
  "apkUrl": "https://github.com/KizuriStudio/releases/releases/download/v1.0.0/CaligoModeler.apk",
  "sha256": "hex",
  "publishedAt": "2026-12-23",
  "notes": ["Primeira linha das novidades", "Segunda linha"]
}
```

O aplicativo consulta esse arquivo ao abrir e em Ajuda > Atualizações, compara `versionCode` com a versão instalada, baixa o APK para o cache, confere o SHA-256 e abre o instalador do Android via FileProvider. A permissão de instalar aplicativos desconhecidos é pedida na primeira atualização.
