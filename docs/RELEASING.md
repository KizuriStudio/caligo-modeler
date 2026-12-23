# Publicar uma versão estável

O canal estável fica no repositório público `KizuriStudio/releases`, que hospeda os aplicativos da Kizuri Studio. Cada aplicativo tem sua própria pasta e seu próprio manifesto; a raiz do repositório não fala de novidades nem de um aplicativo específico.

## Assinatura

As versões estáveis do Caligo Modeler são assinadas com a chave de produção `caligo-release.keystore`, guardada no cofre privado da Kizuri Studio. O workflow `.github/workflows/release.yml` recebe a chave e as senhas pelos secrets do repositório:

- `CALIGO_KEYSTORE_B64`
- `CALIGO_KEYSTORE_PASSWORD`
- `CALIGO_KEY_ALIAS`
- `CALIGO_KEY_PASSWORD`

O build de desenvolvimento continua usando `keystore/debug.keystore`. A chave de produção nunca é commitada no repositório público.

## Estrutura por aplicativo

- Manifesto do Caligo Modeler: `caligo-modeler/latest.json`.
- Futuros aplicativos usam `<aplicativo>/latest.json`.
- Tags de release no repositório central usam o prefixo do aplicativo: `caligo-modeler-v1.0.1`.
- O APK do Caligo Modeler é publicado como `CaligoModeler.apk` na release da tag correspondente.
- O `latest.json` da raiz existe apenas como compatibilidade temporária com o atualizador da 1.0.0 e também aponta para a versão estável mais recente do Caligo Modeler.

## Passos

1. Atualize o código, o README e os textos internos. O build de desenvolvimento no `main` continua com sufixo `-dev`.
2. Faça commit e push no `main` e confira o CI verde.
3. Crie e envie a tag da versão no repositório de código, por exemplo `v1.0.1`. O workflow `Release` calcula o `versionCode` como `MAJOR * 10000 + MINOR * 100 + PATCH` (para `1.0.1`, `10001`), compila o APK release com a chave de produção, confere a assinatura com `apksigner` e publica o artefato `CaligoModeler-1.0.1`.
4. Baixe o artefato do run da tag e confira o `sha256.txt`.
5. No repositório `KizuriStudio/releases`, crie uma release com a tag `caligo-modeler-v1.0.1`, título `Caligo Modeler 1.0.1` e o arquivo `CaligoModeler.apk`. As notas da release devem ser neutras: requisitos, SHA-256 e instruções de instalação, sem lista de novidades ou recursos.
6. Atualize `caligo-modeler/latest.json` no `main` com `versionCode`, `versionName`, `packageName`, `apkUrl`, `sha256` e `publishedAt`. Não use o campo `notes`. Atualize também o `latest.json` da raiz para manter a compatibilidade com a 1.0.0.
7. Confira que o link do APK responde 200, que o SHA-256 baixado bate com o arquivo e que o manifesto responde no caminho do aplicativo.
8. Se quiser anunciar no Discord, use apenas o canal de lançamentos, fale somente da versão estável e não divulgue o repositório de código nem builds de desenvolvimento.

## Formato do latest.json por aplicativo

```json
{
  "versionCode": 10001,
  "versionName": "1.0.1",
  "packageName": "me.kizuristudio.caligomodeler",
  "apkUrl": "https://github.com/KizuriStudio/releases/releases/download/caligo-modeler-v1.0.1/CaligoModeler.apk",
  "sha256": "hex",
  "publishedAt": "2026-12-23"
}
```

O aplicativo usa o próprio `applicationId` para escolher a pasta do manifesto, compara `versionCode` com a versão instalada, aceita apenas URLs HTTPS de `github.com`, `raw.githubusercontent.com` e `objects.githubusercontent.com`, verifica o `packageName`, confere o SHA-256 do APK, valida a assinatura de produção da Kizuri Studio e abre o instalador do Android via FileProvider. A permissão de instalar aplicativos desconhecidos é pedida na primeira atualização.
