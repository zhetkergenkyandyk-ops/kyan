# Авторы и лицензии

| Что | Откуда | Лицензия |
|---|---|---|
| Движок Quanta Engine | исходники владельца репозитория; доработки для игры — `engine/quanta-nol.patch` | как у движка |
| Люди, часть анимаций | [Microsoft Rocketbox](https://github.com/microsoft/Microsoft-Rocketbox), © Microsoft | MIT, текст ниже |
| Предметы, растения, техника-реквизит, текстуры поверхностей | [Poly Haven](https://polyhaven.com) | CC0 |
| Автомат, дробовик, пулемёт, камуфляж рукавов, обломки, дроны, БТР, грузовики, уровни, декали, обои, логотип | сделаны для игры, генераторы в `tools/` | — |
| Музыка, выстрелы, взрывы, моторы, рация | синтезированы, `tools/make_sfx.py`, `tools/make_sfx2.py` | — |
| Голоса | синтез [Piper](https://github.com/OHF-Voice/piper1-gpl), голоса ru_RU `dmitri`, `denis`, `ruslan`, `irina` и uk_UA `ukrainian_tts` из [rhasspy/piper-voices](https://huggingface.co/rhasspy/piper-voices) | `dmitri`, `denis`, `ukrainian_tts` — данные CC0; **`ruslan` — CC BY-NC-SA 4.0, только некоммерческое использование**; у `irina` лицензия данных в карточке не указана |

## Звуки из Red Eclipse

Файлы ниже получены из звуков игры [Red Eclipse](https://github.com/redeclipse/base) (перекодированы, обрезаны, частично изменены высота тона и частоты).
Производные файлы распространяются на условиях [CC BY-SA 3.0](https://creativecommons.org/licenses/by-sa/3.0/).

| Файлы в `game/sfx` | Автор исходника |
|---|---|
| `pain*`, `painz*`, `pain_low`, `die*`, `ua_die*`, `ua_pain*`, `conc_step*`, `crash`, `ricochet1` | Red Eclipse Team, 2009–2017 |
| `fire`, `wind_cold`, `door` | Quinton «quin» Reeves, Alex «blackshoe» Anguix |
| `wind` | Batuhan Bozkurt |
| `drip` | Mike «Acclivity», Dob «dobroide» Roide |
| `night` | Richard «RHumphries» Humphries |
| `birds` (CC BY 3.0) | Dob «dobroide» Roide |
| `rain` (CC BY 3.0) | Slawek «Q009» Blauciak |

## Microsoft Rocketbox: MIT License

Copyright (c) Microsoft Corporation.

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

Если захотите продавать игру, сначала замените голоса `ruslan` (Дед, Гранит, Сова) и `irina` (мама): имена голосов меняются в таблице `WHO` в `tools/make_voice.py`.
