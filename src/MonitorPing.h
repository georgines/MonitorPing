#ifndef MONITOR_PING_H
#define MONITOR_PING_H

#include "lwip/ip_addr.h"
#include "lwip/pbuf.h"
#include "lwip/raw.h"
#include <stdint.h>

constexpr uint32_t MONITOR_PING_TIMEOUT_PADRAO_MS = 1000;
constexpr uint32_t MONITOR_PING_TEMPO_ESPERA_VERIFICACAO_MS = 10;
constexpr uint32_t MONITOR_PING_TIMEOUT_RESOLUCAO_DNS_MS = 5000;

struct EstatisticasPing
{
    double latenciaMinimaMs = 0.0;
    double latenciaMediaMs = 0.0;
    double latenciaMaximaMs = 0.0;
    uint32_t quantidadeDisparos = 0;
    uint32_t quantidadeRespostas = 0;
    uint32_t quantidadePerdas = 0;
};

using CallbackDisparoPing = void (*)(const char *endereco_ip_string, double latencia_ms, void *ponteiro_contexto);

using CallbackConclusaoPing = void (*)(const EstatisticasPing &estatisticas, void *ponteiro_contexto);

enum class ErroMonitorPing : uint8_t
{
    SUCESSO = 0,
    PARAMETROS_INVALIDOS,
    RESOLUCAO_DNS_FALHOU,
    PREPARO_ICMP_FALHOU,
    ENVIO_ICMP_FALHOU,
    SEM_RESPOSTAS
};

class MonitorPing
{
public:
    MonitorPing();

    MonitorPing &setarCallbackDisparo(CallbackDisparoPing novo_callback, void *novo_contexto);

    MonitorPing &setarCallbackConclusao(CallbackConclusaoPing novo_callback, void *novo_contexto);

    MonitorPing &setarTimeoutPadraoMs(uint32_t novo_timeout_ms);

    ErroMonitorPing
    ping(const ip_addr_t *endereco_ip, uint32_t quantidade_disparos, uint32_t intervalo_ms);

    ErroMonitorPing
    ping(const char *endereco_texto, uint32_t quantidade_disparos, uint32_t intervalo_ms);

private:
    struct EstadoInternoPing
    {
        struct raw_pcb *ponteiroPcbIcmp = nullptr;
        ip_addr_t enderecoDestinoPing{};
        uint16_t identificadorPing = 0x1234;
        uint16_t numeroSequenciaPing = 0;
        uint64_t instanteEnvioMicros = 0;
        uint64_t ultimoTempoRespostaMicros = 0;
        volatile bool respostaRecebida = false;
    };

    struct EstadoResolucaoDns
    {
        ip_addr_t enderecoResolvido{};
        volatile bool resolucaoConcluida = false;
        volatile bool resolucaoComSucesso = false;
    };

    EstadoInternoPing estadoPing{};
    uint32_t tempoTimeoutPadraoMs = MONITOR_PING_TIMEOUT_PADRAO_MS;
    CallbackDisparoPing callbackDisparoRegistrado = nullptr;
    void *contextoDisparoRegistrado = nullptr;
    CallbackConclusaoPing callbackConclusaoRegistrado = nullptr;
    void *contextoConclusaoRegistrado = nullptr;

    static u8_t tratarRespostaIcmpEstatico(void *ponteiro_instancia, struct raw_pcb *ponteiro_pcb, struct pbuf *ponteiro_buffer, const ip_addr_t *endereco_remetente);

    static void tratarRespostaDnsEstatico(const char *nome_host, const ip_addr_t *endereco_resolvido, void *ponteiro_estado);

    u8_t tratarRespostaIcmp(struct raw_pcb *ponteiro_pcb, struct pbuf *ponteiro_buffer, const ip_addr_t *endereco_remetente);

    bool prepararBlocoControleIcmp(const ip_addr_t &endereco_destino);
    bool enviarPingInterno();
    bool aguardarRespostaPing(uint32_t tempo_timeout_ms, double &latencia_ms);
    bool converterTextoParaEnderecoIp(const char *endereco_texto, ip_addr_t &endereco_saida);
    bool obterEnderecoParaTexto(const char *endereco_texto, ip_addr_t &endereco_saida);
    bool resolverDns(const char *nome_host, ip_addr_t &endereco_saida);
    ErroMonitorPing executarPingComEndereco(const ip_addr_t &endereco_destino, uint32_t quantidade_disparos, uint32_t intervalo_ms);
    ErroMonitorPing executarSequenciaPing(uint32_t quantidade_disparos, uint32_t intervalo_ms, EstatisticasPing &estatisticas_saida);
};

#endif // MONITOR_PING_H
