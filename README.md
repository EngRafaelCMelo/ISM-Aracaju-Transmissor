# Supervisório de Pressão — ISM Engenharia

Projeto demonstrativo de um sistema supervisório de pressão usando uma ESP32 e
uma tela TFT SPI de 3,5" com resolução de 480 × 320 pixels e controlador
ILI9488.

A interface recebe por ESP-NOW uma pressão entre 0 e 3000 psi e exibe barra
proporcional, limites de alarme, tendência e estado operacional. A tela indica
perda de sinal após cinco segundos sem receber dados.

## Hardware

- ESP32 Dev Module
- Tela TFT SPI 3,5" 480 × 320, ILI9488
- Segunda ESP32 para o transmissor
- Transdutor de pressão
- Cabos de conexão
- Fonte de alimentação adequada para a tela

## Ligações

| Sinal da tela | GPIO da ESP32 |
| --- | ---: |
| CS | 5 |
| RST | 33 |
| DC | 27 |
| MOSI | 23 |
| SCLK | 18 |
| MISO | 19 |

Os pinos de alimentação e iluminação da tela devem ser ligados conforme as
especificações do módulo utilizado. A ESP32 trabalha com sinais lógicos de
3,3 V.

## Recursos da interface

- Identificação **ISM Engenharia**
- Crédito **Projeto de Rafael C. Melo**
- Escala de 0 a 3000 psi
- Indicação numérica e barra proporcional
- Limites baixo e alto
- Estados normal, atenção e alarme
- Indicação de tendência
- Recepção de pressão via ESP-NOW
- Indicação de perda de comunicação
- Orientação em paisagem girada em 180°

## Ambiente de desenvolvimento

O projeto utiliza:

- PlatformIO
- Framework Arduino para ESP32
- Biblioteca `TFT_eSPI`

A configuração do driver, dos pinos e da frequência SPI está em
`platformio.ini`.

## Ligações do transmissor sem ADS1115

Com resistor shunt de `150 ohms` em um transdutor `4-20 mA`, a tensão lida no
GPIO `34` da ESP32 será:

| Corrente | Tensão no shunt | Pressão |
| ---: | ---: | ---: |
| 4 mA | 0,6 V | 0 psi |
| 20 mA | 3,0 V | 3000 psi |

Ligações típicas para transdutor 4-20 mA de dois fios:

| Ligação | Conectar em |
| --- | --- |
| `+24 V` da fonte | `+` do transdutor |
| `-` do transdutor | GPIO `34` da ESP32 e uma ponta do resistor de 150 ohms |
| Outra ponta do resistor de 150 ohms | `GND` comum |
| `GND` da fonte de 24 V | `GND` comum |
| `GND` da ESP32 | `GND` comum |

Nesse arranjo, o GPIO `34` mede a tensão sobre o resistor shunt. A entrada
analógica da ESP32 não deve receber tensão acima de `3,3 V`; com shunt de
150 ohms, a leitura máxima esperada é `3,0 V`.

## Compilar

No terminal do PlatformIO:

```bash
pio run -e receiver
pio run -e transmitter
```

## Gravar na ESP32

Para gravar a ESP32 conectada à tela:

```bash
pio run -e receiver --target upload
```

Para gravar a ESP32 conectada ao ADS1115/transdutor:

```bash
pio run -e transmitter --target upload
```

Para acompanhar as medições pela porta serial:

```bash
pio device monitor --baud 115200
```

## Envio da pressão por ESP-NOW

O firmware `transmitter` lê o GPIO `34`, converte a tensão para PSI e envia um
único `float` por ESP-NOW. O firmware `receiver` recebe esse valor e
atualiza a tela.

Por padrão, o transmissor envia em broadcast:

```cpp
uint8_t receiverMac[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
```

Se quiser envio direto, troque esse valor em `src/transmitter.cpp` pelo MAC
impresso no monitor serial do receptor.

## Calibração do transdutor

No arquivo `src/transmitter.cpp`, ajuste:

```cpp
constexpr float PRESSURE_MIN_PSI = 0.0f;
constexpr float PRESSURE_MAX_PSI = 3000.0f;
constexpr float SENSOR_MIN_VOLTAGE = 0.6f;
constexpr float SENSOR_MAX_VOLTAGE = 3.0f;
```

Esses valores significam: `0,6 V = 0 psi` e `3,0 V = 3000 psi`, que corresponde
ao resistor shunt de `150 ohms` em um sinal de `4-20 mA`.

## Autor

Projeto de Rafael C. Melo — ISM Engenharia.
