# Docker 開発環境

## 使い方

1. Docker Desktop や OrbStack など、Docker を実行できる環境を起動する。
2. VS Code に Dev Containers 拡張機能をインストールする。
3. ft_irc リポジトリを VS Code で開く。
4. コマンドパレットから `Dev Containers: Reopen in Container` を実行する。

macOS と Docker を切り替えるときは、ビルド前に必ず現在の環境で `make fclean` を実行して生成物を作り直す。

## サービス

| サービス | 内容 | `dev` からの接続先 |
| --- | --- | --- |
| `dev` | Ubuntu 22.04。ircserv のビルド・実行と、irssi・nc による接続に使う | `localhost` |
| `ngircd` | 比較用の IRC サーバー ngIRCd。パスワードは `pass` | `ngircd` の 6667 番 |
| `ergo` | 比較用の IRC サーバー Ergo。パスワードなし | `ergo` の 6667 番 |

## 動作確認

ビルドして起動する。

```sh
make
./ircserv 6667 pass
```

接続する。

```sh
nc -C localhost 6667
nc -C ngircd 6667
nc -C ergo 6667
```

```sh
irssi -c localhost -p 6667 -w pass -n alice
irssi -c ngircd -p 6667 -w pass -n bob
irssi -c ergo -p 6667 -n carol
```

生成物を削除する。

```sh
make fclean
```
