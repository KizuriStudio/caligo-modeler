# Publicar uma versão estável

O canal estável fica no repositório público `KizuriStudio/releases`, que hospeda os aplicativos da Kizuri Studio. Cada aplicativo tem sua própria pasta e seu próprio manifesto. A raiz do repositório não tem manifesto nem texto sobre novidades de um aplicativo específico.

## Assinatura

As versões estáveis do Caligo Modeler são assinadas com a chave de produção `caligo-release.keystore`, guardada no cofre privado da Kizuri Studio. O workflow `.github/workflows/caligo-modeler-release.yml`, que fica no repositório `KizuriStudio/releases`, recebe a chave e as senhas pelos secrets desse repositório:

- `CALIGO_KEYSTORE_B64`
- `CALIGO_KEYSTORE_PASSWORD`
- `CALIGO_KEY_ALIAS`
- `CALIGO_KEY_PASSWORD`

O build de desenvolvimento continua usando `keystore/debug.keystore` no repositório de código. A chave de produção nunca é commitada em repositório público, e o repositório de código não guarda segredos de release nem cria tags de versão estável.

O repositório de código é privado. Para o workflow do repositório de releases conseguir fazer checkout dele, crie um token com permissão de leitura desse repositório e salve como secret `CODE_REPO_TOKEN` no repositório `KizuriStudio/releases`. O workflow já usa esse secret quando presente.

## Estrutura por aplicativo

- Manifesto do Caligo Modeler: `caligo-modeler/latest.json`. É o único manifesto do aplicativo.
- Futuros aplicativos usam `<aplicativo>/latest.json`.
- Tags de release no repositório central usam o prefixo do aplicativo: `caligo-modeler-v1.0.1`.
- O APK do Caligo Modeler é publicado como `CaligoModeler.apk` na release da tag correspondente.
- Não existe `latest.json` na raiz do repositório de releases.

## Passos

1. Atualize o código, o README e os textos internos no `main`. O build de desenvolvimento no `main` continua com sufixo `-dev`.
2. Faça commit e push no `main` do repositório de código e confira o CI `Android` verde.
3. No repositório `KizuriStudio/releases`, abra Actions > Caligo Modeler release > Run workflow e informe a versão no formato `MAJOR.MINOR.PATCH`, por exemplo `1.0.1`. O workflow:
   - faz checkout do `main` do repositório de código;
   - roda os testes do núcleo C++ no host;
   - calcula o `versionCode` como `MAJOR * 10000 + MINOR * 100 + PATCH` (para `1.0.1`, `10001`);
   - compila o APK release com a chave de produção e confere a assinatura com `apksigner`;
   - gera o `sha256.txt` e guarda o artefato `CaligoModeler-1.0.1`;
   - publica a release `caligo-modeler-v1.0.1` com título `Caligo Modeler 1.0.1`, o arquivo `CaligoModeler.apk` e notas neutras (requisitos, tamanho, SHA-256 e instruções de instalação, sem lista de novidades ou recursos);
   - atualiza `caligo-modeler/latest.json` no `main` com `versionCode`, `versionName`, `packageName`, `apkUrl`, `sha256` e `publishedAt`, sem o campo `notes`.
4. Confira o run do workflow, a release publicada e o manifesto atualizado. Baixe o link do APK, compare o SHA-256 com o manifesto e confira o certificado com `apksigner` ou com o próprio workflow.
5. Se quiser anunciar no Discord, use apenas o canal de lançamentos, fale somente da versão estável e não divulgue o repositório de código nem builds de desenvolvimento.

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
