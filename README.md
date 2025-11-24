# MonitorPing

Biblioteca em C++ para Raspberry Pi Pico W que dispara pings ICMP, registra latências e consolida estatísticas prontas para telemetria.

## Recursos principais
- Dispara sequências ICMP com intervalo configurável entre cada requisição.
- Aceita destinos como `ip_addr_t`, domínio ou IPv4 em texto.
- Entrega estatísticas completas (mínimo, média, máximo e perdas) no callback de conclusão.
- Callbacks encadeáveis com estilo builder para disparo e conclusão.
- Retorna `ErroMonitorPing` para deixar o fluxo de tratamento explícito.

## Requisitos
- Raspberry Pi Pico W usando Pico SDK 2.2.0.
- Biblioteca `Wifi` deste repositório para estabelecer a conexão antes do ping.
- Stdio padrão inicializado com `stdio_init_all()` (garanta que o UART esteja habilitado no `CMakeLists.txt`).


## Como integrar ao projeto
```cmake
add_subdirectory(Wifi)
add_subdirectory(MonitorPing)


pico_enable_stdio_uart(main.elf 1)
pico_enable_stdio_usb(main.elf 0)

target_link_libraries(main.elf
  PRIVATE
    Wifi
    MonitorPing
)
```

Em seguida inclua o cabeçalho onde o monitoramento será utilizado:

```cpp
#include "MonitorPing.h"
```

## Exemplo prático

```cpp
#include <stdio.h>
#include "pico/stdlib.h"
#include "Wifi.h"
#include "MonitorPing.h"


#define SSID_REDE "REDE_WIFI"
#define SENHA_REDE "SENHA_REDE_WIFI"


void notificarDisparoPing(const char *endereco_ip_string, double latencia_ms, void *ponteiro_contexto)
{
  (void)ponteiro_contexto;
  bool resposta_recebida = latencia_ms >= 0.0;
  if (!resposta_recebida)
  {
    printf("Ping %s: sem resposta\r\n", endereco_ip_string);
    return;
  }

  printf("Ping %s: %.2f ms\r\n", endereco_ip_string, latencia_ms);
}

void notificarConclusaoPing(const EstatisticasPing &estatisticas, void *ponteiro_contexto)
{
  (void)ponteiro_contexto;
  printf(
    "Resumo Ping - Disparos: %u, Respostas: %u, Perdas: %u, Latencia (min/med/max): %.2f/%.2f/%.2f ms\r\n",
    estatisticas.quantidadeDisparos,
    estatisticas.quantidadeRespostas,
    estatisticas.quantidadePerdas,
    estatisticas.latenciaMinimaMs,
    estatisticas.latenciaMediaMs,
    estatisticas.latenciaMaximaMs);
}

void executarMonitorPing()
{
  stdio_init_all();  

  Wifi wifi(SSID_REDE, SENHA_REDE);
  bool wifi_iniciado = wifi.iniciar();
  if (!wifi_iniciado)
  {
    printf("Falha ao iniciar o WiFi.\r\n");
    return;
  }

  printf("WiFi iniciado com sucesso.\r\n");

  MonitorPing monitor_ping;
  monitor_ping.setarCallbackDisparo(notificarDisparoPing, nullptr);
  monitor_ping.setarCallbackConclusao(notificarConclusaoPing, nullptr);
  monitor_ping.setarTimeoutPadraoMs(1200U);

  ErroMonitorPing resultado_ping = monitor_ping.ping("google.com.br", 5U, 500U);

  bool ping_ok = resultado_ping == ErroMonitorPing::SUCESSO;
  if (!ping_ok)
  {
    printf("Falha ao executar ping.\r\n");
  }
}
```

## Documentação da API
- `class MonitorPing`
  - `MonitorPing &setarCallbackDisparo(CallbackDisparoPing callback, void *contexto)`
    - Registra o callback individual de cada disparo. Retorna a instância para encadeamento.
  - `MonitorPing &setarCallbackConclusao(CallbackConclusaoPing callback, void *contexto)`
    - Define o callback final responsável por receber `EstatisticasPing`.
  - `MonitorPing &setarTimeoutPadraoMs(uint32_t timeout_ms)`
    - Define o tempo máximo de espera por resposta. Valor `0` restaura o padrão interno.
  - `ErroMonitorPing ping(const ip_addr_t *endereco_ip, uint32_t quantidade_disparos, uint32_t intervalo_ms)`
    - Usa diretamente um IP já resolvido; retorna `PARAMETROS_INVALIDOS` se o ponteiro for nulo.
  - `ErroMonitorPing ping(const char *endereco_texto, uint32_t quantidade_disparos, uint32_t intervalo_ms)`
    - Resolve domínios/IPv4 em texto; retorna `RESOLUCAO_DNS_FALHOU` quando a conversão falha.
- `using CallbackDisparoPing`
  - Assinatura: `(const char *ip_string, double latencia_ms, void *contexto)` com `latencia_ms = -1.0` indicando falta de resposta.
- `using CallbackConclusaoPing`
  - Assinatura: `(const EstatisticasPing &estatisticas, void *contexto)`.
- `enum class ErroMonitorPing`
  - `SUCESSO`, `PARAMETROS_INVALIDOS`, `RESOLUCAO_DNS_FALHOU`, `PREPARO_ICMP_FALHOU`, `ENVIO_ICMP_FALHOU`, `SEM_RESPOSTAS`.
- `struct EstatisticasPing`
  - Campos: `quantidadeDisparos`, `quantidadeRespostas`, `quantidadePerdas`, `latenciaMinimaMs`, `latenciaMediaMs`, `latenciaMaximaMs`.

## Boas práticas
- Configure o stdio (`stdio_init_all`) e a conexão Wi-Fi antes de chamar `ping`.
- Prefira callbacks curtos para não atrasar o intervalo escolhido entre disparos.
- Utilize `intervalo_ms` compatível com a rede; valores muito baixos aumentam perdas naturais.
- Reaproveite a mesma instância de `MonitorPing` para séries consecutivas de medições.
