<div align="center">

<img src="pictures/NIC-Agni.jpg" width="600" alt="Agni"/>

★ N.I.C. ★

# NIC-Agni

[English](README.md) · **Čeština** · [Русский](README.ru.md)

**Pokojový termostat, ve kterém se nikdo nehrabe** — malá krabička na zdi, na dvě tužkové baterie na
roky, nastavená tlačítky na ní, z telefonu s heslem nebo z místní sítě Zigbee nebo Thread a jinak
ponechaná v klidu. Tlačítka z výroby smějí všechno; zamkne je jen telefon nebo brána a žádný kód
z internetu je neodemkne.

[![License: MIT](https://img.shields.io/badge/License-MIT-red.svg)](https://opensource.org/licenses/MIT)
[![License: CERN-OHL-P v2](https://img.shields.io/badge/License-CERN--OHL--P%20v2-red.svg)](https://ohwr.org/cern_ohl_p_v2.txt)
![Version: 0.3 — concept](https://img.shields.io/badge/version-0.3%20concept-blue.svg)

</div>

> ⚠️ **Koncept 0.3:** požadavky, princip a součástky jsou vybrané a firmware je napsaný pro tři
> verze modulu a dá se přeložit; stránka pro telefon je napsaná a na počítači vyzkoušená proti
> firmwaru; žádná deska není nakreslená, žádné zařízení není postavené a firmware ani stránka na
> žádném neběžely.

## Co to je

**Co dělá.** Drží místnost na teplotě podle týdenního programu tím, že spíná vstup kotle pro
pokojový termostat. Nastavuje se tlačítky na zařízení, přes Bluetooth z telefonu s heslem, nebo
z brány místní sítě Zigbee, u jedné verze i sítě Thread s Matterem, bez cloudu; jakmile telefon
nebo brána tlačítka zamkne, nic zvenčí program nezmění. Totéž zařízení se zamčeným výstupem
slouží jako teploměr, který jen hlásí.

**Pro koho.** Pro každého, kdo se stará o topení v dílně nebo v kanceláři, kde by lidé nastavení
měnili, kdyby mohli; nebo o mnoho místností najednou, v hotelu nebo ve fabrice, z jednoho místního
počítače.

**Jak poznáme, že funguje.**
- Místnost se drží programu a změřená teplota souhlasí s referenčním teploměrem zhruba na ±0,3 K,
  nebo po jedné korekci.
- Mačkání, otevření krabice ani vyndání baterií nikdy nenechá topení zapnuté.
- Jedna sada tužkových baterií vydrží roky.

**Co to není.** Není to centrála chytré domácnosti a nepotřebuje síť ani cloud, i když se umí
připojit do místní sítě Zigbee nebo Thread. Ovládá jeden výstup.

## Části

| část | co to je |
|---|---|
| **zařízení** | krabička na zdi: procesor a rádio v jednom modulu, ve třech verzích ST STM32WB5MMG, ST STM32WBA5MMG nebo Fanstel BM20E; displej, čidlo, bistabilní relé s přepínacím kontaktem do 230 VAC, pět tlačítek do kříže, uprostřed Menu, a šesté, funkční, je-li osazené |
| **stránka** | webová stránka v Chrome nebo Edge v telefonu, nainstalovaná jako aplikace, která zařízení nastavuje přes Bluetooth LE |
| **brána** | volitelná: brána Zigbee na místním počítači, u BM20E i ovladač Matter s hraničním směrovačem Thread, nebo posluchač Bluetooth; zařízení hlásí každému z nich, nastavení bere od brány Zigbee nebo Matter a program Z jen od brány Zigbee |

## Jak to funguje

Procesor skoro pořád spí a každých 10 s se probudí, změří teplotu a vlhkost, porovná teplotu s
programem a v případě potřeby pošle puls do relé. Rychlý pokles teploty, otevřené okno, na chvíli
zastaví topení. Běží z 3,3 V, které ze dvou baterií dělá měnič snižující i zvyšující napětí; cívka
relé bere puls přímo z baterií. Relé je bistabilní, takže mezi pulsy nic nebere; malý budič můstku
obrací proud v jeho jediné cívce. Displej, paměťový LCD, ukazuje pořád a bere několik mikroampér;
stisk kteréhokoli tlačítka v tmavé místnosti rozsvítí jeho přední světlo, je-li osazené. Podržení
tlačítka Menu otevře okno pro telefon na dvě minuty; stránka prokáže heslo pomocí HMAC z náhodného
čísla, takže heslo nikdy neletí vzduchem. Dlouhé podržení vypne výstup pro nouzi, proti mrazu však
podle nastavení topí dál. Ostatní tlačítka, jsou-li osazená, smějí z výroby všechno, i týdenní
program; telefon nebo brána je může zamknout nebo omezit. V síti Zigbee pracuje zařízení jako spící
koncové zařízení: každých pár sekund se ptá svého rodiče na zprávy a hlásí se tak, jak mu to brána
nastaví, po způsobu Zigbee; v síti Thread, u BM20E, je spícím zařízením Matter, připojeným kódem,
který jeho displej ukáže jako QR kód; zařízení bez sítě nic z toho nepoužívá. Krabice se nedá
zneužít k triku: otevření víka baterií, slabé baterie ani nový start nenechají výstup zapnutý,
a hodiny běží dál i při výměně baterií. Každá taková událost se uloží i s časem.

## Kde co najít

Stránky jsou v angličtině.

| stránka | co |
|---|---|
| [`STATUS.md`](STATUS.md) | co je uzavřené, co je otevřené, co ukáže až postavené zařízení |
| [`REQUIREMENTS.md`](REQUIREMENTS.md) | co spíná a měří, napájení, telefon, bezpečnost |
| [`PRINCIPLE.md`](PRINCIPLE.md), [`calc/`](calc/) | bloky, jak se zařízení chová; výpočty jako skript, jeho výsledky v [`calc/out/numbers.md`](calc/out/numbers.md) |
| [`PARTS.md`](PARTS.md) | součástky proti požadavkům, které splňují |
| [`WBA5MMG.md`](WBA5MMG.md), [`BM20E.md`](BM20E.md) | druhá a třetí verze: co se na jejich modulech liší, vývody, spánek, port a rádio |
| [`FRAMES.md`](FRAMES.md) | co jde mezi stránkou v telefonu a jednotkou, bajt po bajtu |
| [`page/`](page/) | stránka pro telefon: prosté HTML a JavaScript s Web Bluetooth; co umí a jak se zkouší, je v jejím [`README.md`](page/README.md) |
| [`firmware/`](firmware/) | firmware tří verzí: jádro v C a port pro každý modul; jak se překládá a zkouší, v jeho [`README.md`](firmware/README.md) |
| [`WHY.md`](WHY.md) | co se zvažovalo a opustilo, a proč |
| [`NAMES.md`](NAMES.md) | jméno a odkud pochází |
| [`CONTRIBUTING.md`](CONTRIBUTING.md) | jak přichází změna |
| [`tools/check.py`](tools/check.py) | kontrola: odkazy platí a výpočty jsou aktuální |

## Co je otevřené

Co je uzavřené, co je otevřené a co ukáže až postavené zařízení, je ve [`STATUS.md`](STATUS.md).
Žádná deska není nakreslená, nic není postavené a firmware na žádném zařízení neběžel. Co není
známé, je ve stránkách označené **open**, a součástka, jejíž list ještě nebyl přečtený, **to read**.

Software pod licencí MIT, viz [LICENSE](LICENSE); návrh hardwaru, stránky a obrázky pod
CERN-OHL-P v2, viz [LICENSE-HW](LICENSE-HW). Dvě části portu BM20E nejsou jen projektu: soubory,
které generují nástroje Matter SDK, `zap-generated/`, nesou poznámku Project CHIP a licenci Apache
2.0; datový model, `agni.zap` a z něj udělaný `agni.matter`, je složený z datových modelů ukázek
Nordicu, pod licencí Nordicu, jen pro čipy Nordicu (viz
[`LICENSE-Nordic.txt`](firmware/port/bm20e/LICENSE-Nordic.txt)), a příkladů Matter SDK, pod
licencí Apache 2.0.

## Poděkování

AI asistentovi Claude (Anthropic) za velkou pomoc s tímto projektem.

Písmena displeje jsou nakreslená z DejaVu Sans, pod licencí Bitstream Vera, změny DejaVu jsou volné
dílo (public domain); poznámka jde s fonty firmwaru.

Vive la résistance ! ✊
