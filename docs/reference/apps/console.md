# CONSOLE

CONSOLE starts the stick's own WiFi network and serves web pages to a phone.
The network exists only while CONSOLE is open.

![The CONSOLE screen](../../../site/screens/console.svg)
![CONSOLE with a phone joined](../../../site/screens/console-joined.svg)

## Screen

| Part | What it shows |
|---|---|
| `SCAN TO JOIN` | A QR code that joins the network. |
| `KEY` | The network key. |
| Status | `no phone yet`, or the number of phones joined. |
| Counter | The number of pages served. |

## Buttons

| Press | What it does |
|---|---|
| A hold | Makes a new key. Every phone must then join again. |
| B hold | Closes CONSOLE and stops the network. |

## Network

| Property | Value |
|---|---|
| Name | `StickDriver` |
| Security | WPA2, with a key made once per device. |
| Key | Eight characters from capitals and digits. It leaves out O, 0, I and 1. |
| Address | `http://192.168.4.1` |
| Phones | Four at most. |

The front page opens by itself on a phone that joins.

## Pages

| Path | What it holds |
|---|---|
| `/` | The stick's readings and a button for each page. |
| `/notes` | The notes: read, add and delete them. |
| `/nvs` | A read-only list of the stored settings. |

`/nvs` shows each stored key with its type and value, and the share of the
settings partition in use. It leaves out the network key.

[How to connect a phone](../../how-to/connect-a-phone.md) gives the steps.

