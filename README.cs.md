<div align="center">

<img src="pictures/NIC-Agni.jpg" width="600" alt="Agni"/>

★ N.I.C. ★

# NIC-Agni

[English](README.md) · **Čeština** · [Русский](README.ru.md)

**Pokojový termostat, ve kterém se nikdo nehrabe** — malá krabička na zdi, na dvě tužkové baterie na
roky, nastavená tlačítky na ní, z telefonu s heslem nebo z místní sítě Zigbee a jinak ponechaná
v klidu. Tlačítka z výroby smějí všechno; zamkne je jen telefon nebo brána a žádný kód z internetu
je neodemkne.

[![License: MIT](https://img.shields.io/badge/License-MIT-red.svg)](https://opensource.org/licenses/MIT)
[![License: CERN-OHL-P v2](https://img.shields.io/badge/License-CERN--OHL--P%20v2-red.svg)](https://ohwr.org/cern_ohl_p_v2.txt)
![Version: 0.2 — concept](https://img.shields.io/badge/version-0.2%20concept-blue.svg)

</div>

> ⚠️ **Koncept 0.2:** požadavky, princip a součástky jsou vybrané; žádná deska není nakreslená,
> žádný firmware ani stránka nejsou napsané, nic není postavené.

## Co to je

**Co dělá.** Drží místnost na teplotě podle týdenního programu tím, že spíná vstup kotle pro
pokojový termostat. Nastavuje se tlačítky na zařízení, přes Bluetooth z telefonu s heslem, nebo
z brány místní sítě Zigbee bez cloudu; jakmile telefon nebo brána tlačítka zamkne, nic na zařízení
program nezmění. Totéž zařízení se zamčeným výstupem slouží jako teploměr, který jen hlásí.

**Pro koho.** Pro každého, kdo se stará o topení v dílně nebo v kanceláři, kde by lidé nastavení
měnili, kdyby mohli; nebo o mnoho místností najednou, v hotelu nebo ve fabrice, z jednoho místního
počítače.

**Jak poznáme, že funguje.**
- Místnost se drží programu a změřená teplota souhlasí s referenčním teploměrem zhruba na ±0,3 K,
  nebo po jedné korekci.
- Mačkání, otevření krabice ani vyndání baterií nikdy nenechá topení zapnuté.
- Jedna sada tužkových baterií vydrží roky.

**Co to není.** Není to centrála chytré domácnosti a nepotřebuje síť ani cloud, i když se umí
připojit do místní sítě Zigbee. Ovládá jeden výstup.

## Části

| část | co to je |
|---|---|
| **zařízení** | krabička na zdi: modul ST s procesorem a rádiem, displej, čidlo, bistabilní relé s přepínacím kontaktem do 230 VAC, pět tlačítek do kříže, uprostřed Menu, a šesté, je-li osazené |
| **stránka** | webová stránka v Chrome nebo Edge v telefonu, nainstalovaná jako aplikace, která zařízení nastavuje přes Bluetooth LE |
| **brána** | volitelná: brána Zigbee na místním počítači, nebo posluchač Bluetooth; zařízení jí hlásí a bere od ní nastavení |

## Jak to funguje

Procesor skoro pořád spí a každých 10 s se probudí, změří teplotu a vlhkost, porovná teplotu
s programem a v případě potřeby pošle puls do relé. Rychlý pokles teploty, otevřené okno, na chvíli
zastaví topení. Běží z 3,3 V, které ze dvou baterií dělá měnič snižující i zvyšující napětí; cívka
relé bere puls přímo z baterií. Relé je bistabilní, takže mezi pulsy nic nebere; malý budič můstku
obrací proud v jeho jediné cívce. Displej, paměťový LCD, ukazuje pořád a bere několik mikroampér;
stisk kteréhokoli tlačítka v tmavé místnosti rozsvítí jeho přední světlo, je-li osazené. Podržení
tlačítka Menu otevře okno pro telefon na dvě minuty; stránka prokáže heslo pomocí HMAC z náhodného
čísla, takže heslo nikdy neletí vzduchem. Dlouhé podržení vypne výstup pro nouzi. Ostatní tlačítka,
jsou-li osazená, smějí z výroby všechno, i týdenní program; telefon nebo brána je může zamknout nebo
omezit. V síti Zigbee pracuje zařízení jako spící koncové zařízení: v nastaveném intervalu se ptá
svého rodiče na zprávy a ozve se, když teplota přejde práh nebo se změní o krok, a jinak jednou za
nastavenou dobu, že žije; zařízení bez sítě nic z toho nepoužívá. Krabice se nedá zneužít k triku:
otevření víka baterií, slabé baterie ani nový start nenechají výstup zapnutý, a když byly baterie
venku, zařízení drží nouzovou teplotu, dokud se znovu nenastaví čas. Každá taková událost se uloží
i s časem.

## Kde co najít

Stránky jsou v angličtině.

| stránka | co |
|---|---|
| [`STATUS.md`](STATUS.md) | co je uzavřené, co je otevřené, co ukáže až postavené zařízení |
| [`REQUIREMENTS.md`](REQUIREMENTS.md) | co spíná a měří, napájení, telefon, bezpečnost |
| [`PRINCIPLE.md`](PRINCIPLE.md), [`calc/`](calc/) | bloky, jak se zařízení chová; výpočty jako skript, jeho výsledky v [`calc/out/numbers.md`](calc/out/numbers.md) |
| [`PARTS.md`](PARTS.md) | součástky proti požadavkům, které splňují |
| [`FRAMES.md`](FRAMES.md) | co jde mezi stránkou v telefonu a jednotkou, bajt po bajtu |
| [`WHY.md`](WHY.md) | co se zvažovalo a opustilo, a proč |
| [`NAMES.md`](NAMES.md) | jméno a odkud pochází |
| [`CONTRIBUTING.md`](CONTRIBUTING.md) | jak přichází změna |
| [`tools/check.py`](tools/check.py) | kontrola: odkazy platí a výpočty jsou aktuální |

## Co je otevřené

Co je uzavřené, co je otevřené a co ukáže až postavené zařízení, je ve [`STATUS.md`](STATUS.md).
Žádná deska není nakreslená a nic není postavené. Co není známé, je ve stránkách označené
**open**, a součástka, jejíž list ještě nebyl přečtený, **to read**.

Software pod licencí MIT, viz [LICENSE](LICENSE); návrh hardwaru, stránky a obrázky pod
CERN-OHL-P v2, viz [LICENSE-HW](LICENSE-HW).

## Poděkování

AI asistentovi Claude (Anthropic) za velkou pomoc s tímto projektem.

Vive la résistance ! ✊
