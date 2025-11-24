#include "MonitorPing.h"

#include "lwip/dns.h"
#include "lwip/icmp.h"
#include "lwip/inet_chksum.h"
#include "lwip/ip4_addr.h"
#include "lwip/prot/ip4.h"
#include "lwip/timeouts.h"
#include "pico/cyw43_arch.h"
#include "pico/stdlib.h"

#include <stdio.h>

MonitorPing::MonitorPing() = default;

MonitorPing &MonitorPing::setarCallbackDisparo(CallbackDisparoPing novo_callback, void *novo_contexto)
{
    callbackDisparoRegistrado = novo_callback;
    contextoDisparoRegistrado = novo_contexto;
    return *this;
}

MonitorPing &MonitorPing::setarCallbackConclusao(CallbackConclusaoPing novo_callback, void *novo_contexto)
{
    callbackConclusaoRegistrado = novo_callback;
    contextoConclusaoRegistrado = novo_contexto;
    return *this;
}

MonitorPing &MonitorPing::setarTimeoutPadraoMs(uint32_t novo_timeout_ms)
{
    bool timeout_invalido = novo_timeout_ms == 0U;
    if (timeout_invalido)
    {
        tempoTimeoutPadraoMs = MONITOR_PING_TIMEOUT_PADRAO_MS;
        return *this;
    }

    tempoTimeoutPadraoMs = novo_timeout_ms;
    return *this;
}

ErroMonitorPing MonitorPing::ping(const ip_addr_t *endereco_ip, uint32_t quantidade_disparos, uint32_t intervalo_ms)
{
    bool ponteiro_invalido = endereco_ip == nullptr;
    if (ponteiro_invalido)
    {
        return ErroMonitorPing::PARAMETROS_INVALIDOS;
    }

    return executarPingComEndereco(*endereco_ip, quantidade_disparos, intervalo_ms);
}

ErroMonitorPing MonitorPing::ping(const char *endereco_texto, uint32_t quantidade_disparos, uint32_t intervalo_ms)
{
    bool texto_invalido = (endereco_texto == nullptr) || (endereco_texto[0] == '\0');
    if (texto_invalido)
    {
        return ErroMonitorPing::PARAMETROS_INVALIDOS;
    }

    ip_addr_t endereco_resolvido{};
    bool endereco_obtido = obterEnderecoParaTexto(endereco_texto, endereco_resolvido);
    if (!endereco_obtido)
    {
        return ErroMonitorPing::RESOLUCAO_DNS_FALHOU;
    }

    return executarPingComEndereco(endereco_resolvido, quantidade_disparos, intervalo_ms);
}

ErroMonitorPing MonitorPing::executarPingComEndereco(const ip_addr_t &endereco_destino, uint32_t quantidade_disparos, uint32_t intervalo_ms)
{
    bool quantidade_invalida = quantidade_disparos == 0U;
    if (quantidade_invalida)
    {
        return ErroMonitorPing::PARAMETROS_INVALIDOS;
    }

    bool pcb_preparado = prepararBlocoControleIcmp(endereco_destino);
    if (!pcb_preparado)
    {
        return ErroMonitorPing::PREPARO_ICMP_FALHOU;
    }

    EstatisticasPing estatisticas{};
    estatisticas.quantidadeDisparos = quantidade_disparos;

    ErroMonitorPing erro_execucao =
        executarSequenciaPing(quantidade_disparos, intervalo_ms, estatisticas);

    bool possui_callback_conclusao = callbackConclusaoRegistrado != nullptr;
    if (possui_callback_conclusao)
    {
        callbackConclusaoRegistrado(estatisticas, contextoConclusaoRegistrado);
    }

    return erro_execucao;
}

ErroMonitorPing MonitorPing::executarSequenciaPing(uint32_t quantidade_disparos, uint32_t intervalo_ms, EstatisticasPing &estatisticas_saida)
{
    estatisticas_saida.quantidadeRespostas = 0;
    estatisticas_saida.quantidadePerdas = 0;
    estatisticas_saida.latenciaMinimaMs = 0.0;
    estatisticas_saida.latenciaMaximaMs = 0.0;
    estatisticas_saida.latenciaMediaMs = 0.0;

    bool primeira_resposta = true;
    double soma_latencias_ms = 0.0;

    char endereco_texto[IPADDR_STRLEN_MAX];
    const char *ponteiro_texto =
        ipaddr_ntoa_r(&estadoPing.enderecoDestinoPing, endereco_texto, sizeof(endereco_texto));
    bool texto_invalido = ponteiro_texto == nullptr;
    if (texto_invalido)
    {
        endereco_texto[0] = '\0';
    }

    for (uint32_t indice_disparo = 0; indice_disparo < quantidade_disparos; indice_disparo++)
    {
        bool envio_concluido = enviarPingInterno();
        if (!envio_concluido)
        {
            return ErroMonitorPing::ENVIO_ICMP_FALHOU;
        }

        double latencia_ms = 0.0;
        bool resposta_recebida = aguardarRespostaPing(tempoTimeoutPadraoMs, latencia_ms);

        double latencia_para_callback = latencia_ms;
        if (!resposta_recebida)
        {
            latencia_para_callback = -1.0;
            estatisticas_saida.quantidadePerdas++;
        }
        else
        {
            estatisticas_saida.quantidadeRespostas++;
            soma_latencias_ms += latencia_ms;

            if (primeira_resposta)
            {
                estatisticas_saida.latenciaMinimaMs = latencia_ms;
                estatisticas_saida.latenciaMaximaMs = latencia_ms;
                primeira_resposta = false;
            }
            else
            {
                bool latencia_menor = latencia_ms < estatisticas_saida.latenciaMinimaMs;
                if (latencia_menor)
                {
                    estatisticas_saida.latenciaMinimaMs = latencia_ms;
                }

                bool latencia_maior = latencia_ms > estatisticas_saida.latenciaMaximaMs;
                if (latencia_maior)
                {
                    estatisticas_saida.latenciaMaximaMs = latencia_ms;
                }
            }
        }

        bool possui_callback_disparo = callbackDisparoRegistrado != nullptr;
        if (possui_callback_disparo)
        {
            callbackDisparoRegistrado(endereco_texto, latencia_para_callback,
                                      contextoDisparoRegistrado);
        }

        uint32_t proximo_indice = indice_disparo + 1U;
        bool ainda_tem_disparos = proximo_indice < quantidade_disparos;
        bool deve_aguardar = (intervalo_ms > 0U) && ainda_tem_disparos;
        if (deve_aguardar)
        {
            sleep_ms(intervalo_ms);
        }
    }

    bool possui_respostas = estatisticas_saida.quantidadeRespostas > 0U;
    if (possui_respostas)
    {
        estatisticas_saida.latenciaMediaMs =
            soma_latencias_ms / static_cast<double>(estatisticas_saida.quantidadeRespostas);
        return ErroMonitorPing::SUCESSO;
    }

    return ErroMonitorPing::SEM_RESPOSTAS;
}

bool MonitorPing::converterTextoParaEnderecoIp(const char *endereco_texto,
                                               ip_addr_t &endereco_saida)
{
    ip4_addr_t endereco_ipv4;
    bool conversao_ok = ip4addr_aton(endereco_texto, &endereco_ipv4);
    if (!conversao_ok)
    {
        return false;
    }

    ip_addr_copy_from_ip4(endereco_saida, endereco_ipv4);
    return true;
}

bool MonitorPing::resolverDns(const char *nome_host, ip_addr_t &endereco_saida)
{
    bool nome_invalido = (nome_host == nullptr) || (nome_host[0] == '\0');
    if (nome_invalido)
    {
        return false;
    }

    EstadoResolucaoDns estado{};
    err_t resultado_dns = dns_gethostbyname(nome_host, &estado.enderecoResolvido, MonitorPing::tratarRespostaDnsEstatico, &estado);

    bool retorno_imediato = resultado_dns == ERR_OK;
    if (retorno_imediato)
    {
        ip_addr_copy(endereco_saida, estado.enderecoResolvido);
        return true;
    }

    bool resolucao_em_andamento = resultado_dns == ERR_INPROGRESS;
    if (!resolucao_em_andamento)
    {
        printf("MonitorPing: falha DNS (%d) para %s\n", resultado_dns, nome_host);
        return false;
    }

    uint64_t instante_inicial_micros = time_us_64();
    uint64_t limite_espera_micros =
        static_cast<uint64_t>(MONITOR_PING_TIMEOUT_RESOLUCAO_DNS_MS) * 1000ULL;

    while (true)
    {
        cyw43_arch_poll();
        sys_check_timeouts();

        bool resolucao_finalizada = estado.resolucaoConcluida;
        if (resolucao_finalizada)
        {
            bool sucesso = estado.resolucaoComSucesso;
            if (sucesso)
            {
                ip_addr_copy(endereco_saida, estado.enderecoResolvido);
            }
            return sucesso;
        }

        uint64_t tempo_decorrido = time_us_64() - instante_inicial_micros;
        bool atingiu_limite = tempo_decorrido >= limite_espera_micros;
        if (atingiu_limite)
        {
            break;
        }

        sleep_ms(MONITOR_PING_TEMPO_ESPERA_VERIFICACAO_MS);
    }

    printf("MonitorPing: timeout de DNS para %s\n", nome_host);
    return false;
}

bool MonitorPing::obterEnderecoParaTexto(const char *endereco_texto, ip_addr_t &endereco_saida)
{
    bool texto_invalido = (endereco_texto == nullptr) || (endereco_texto[0] == '\0');
    if (texto_invalido)
    {
        return false;
    }

    bool conversao_ok = converterTextoParaEnderecoIp(endereco_texto, endereco_saida);
    if (conversao_ok)
    {
        return true;
    }

    bool dns_ok = resolverDns(endereco_texto, endereco_saida);
    if (dns_ok)
    {
        return true;
    }

    printf("MonitorPing: endereco invalido ou sem DNS: %s\n", endereco_texto);
    return false;
}

u8_t MonitorPing::tratarRespostaIcmpEstatico(void *ponteiro_instancia, struct raw_pcb *ponteiro_pcb, struct pbuf *ponteiro_buffer, const ip_addr_t *endereco_remetente)
{
    MonitorPing *instancia = static_cast<MonitorPing *>(ponteiro_instancia);
    return instancia->tratarRespostaIcmp(ponteiro_pcb, ponteiro_buffer, endereco_remetente);
}

void MonitorPing::tratarRespostaDnsEstatico(const char *nome_host, const ip_addr_t *endereco_resolvido, void *ponteiro_estado)
{
    (void)nome_host;

    bool estado_invalido = ponteiro_estado == nullptr;
    if (estado_invalido)
    {
        return;
    }

    EstadoResolucaoDns *estado_dns = static_cast<EstadoResolucaoDns *>(ponteiro_estado);

    bool endereco_disponivel = endereco_resolvido != nullptr;
    if (endereco_disponivel)
    {
        ip_addr_copy(estado_dns->enderecoResolvido, *endereco_resolvido);
        estado_dns->resolucaoComSucesso = true;
    }
    else
    {
        estado_dns->resolucaoComSucesso = false;
    }

    estado_dns->resolucaoConcluida = true;
}

u8_t MonitorPing::tratarRespostaIcmp(struct raw_pcb *ponteiro_pcb, struct pbuf *ponteiro_buffer, const ip_addr_t *endereco_remetente)
{
    (void)ponteiro_pcb;

    bool buffer_invalido =
        (ponteiro_buffer == nullptr) ||
        (ponteiro_buffer->len < (sizeof(struct ip_hdr) + sizeof(struct icmp_echo_hdr)));
    if (buffer_invalido)
    {
        return 0;
    }

    struct ip_hdr *cabecalho_ip = (struct ip_hdr *)ponteiro_buffer->payload;
    u8_t tamanho_cabecalho_ip_bytes = IPH_HL(cabecalho_ip) * 4U;

    bool tamanho_insuficiente =
        ponteiro_buffer->len < (tamanho_cabecalho_ip_bytes + sizeof(struct icmp_echo_hdr));
    if (tamanho_insuficiente)
    {
        return 0;
    }

    struct icmp_echo_hdr *cabecalho_icmp =
        (struct icmp_echo_hdr *)((uint8_t *)ponteiro_buffer->payload + tamanho_cabecalho_ip_bytes);

    bool nao_e_resposta_echo = cabecalho_icmp->type != ICMP_ER;
    if (nao_e_resposta_echo)
    {
        return 0;
    }

    uint16_t identificador_resposta = lwip_htons(cabecalho_icmp->id);
    uint16_t sequencia_resposta = lwip_htons(cabecalho_icmp->seqno);

    bool identificador_diferente = identificador_resposta != estadoPing.identificadorPing;
    bool sequencia_diferente = sequencia_resposta != estadoPing.numeroSequenciaPing;
    if (identificador_diferente || sequencia_diferente)
    {
        return 0;
    }

    uint64_t instante_atual_micros = time_us_64();
    estadoPing.ultimoTempoRespostaMicros = instante_atual_micros - estadoPing.instanteEnvioMicros;
    estadoPing.respostaRecebida = true;

    double latencia_ms = static_cast<double>(estadoPing.ultimoTempoRespostaMicros) / 1000.0;

    printf("MonitorPing: resposta de %s, id=%u, latencia=%.2f ms\n",
           ip4addr_ntoa(ip_2_ip4(endereco_remetente)), identificador_resposta, latencia_ms);

    return 1;
}

bool MonitorPing::prepararBlocoControleIcmp(const ip_addr_t &endereco_destino)
{
    bool pcb_existente = estadoPing.ponteiroPcbIcmp != nullptr;
    if (pcb_existente)
    {
        raw_remove(estadoPing.ponteiroPcbIcmp);
        estadoPing.ponteiroPcbIcmp = nullptr;
    }

    estadoPing.ponteiroPcbIcmp = raw_new(IP_PROTO_ICMP);
    bool criacao_falhou = estadoPing.ponteiroPcbIcmp == nullptr;
    if (criacao_falhou)
    {
        printf("MonitorPing: falha ao criar RAW PCB ICMP.\n");
        return false;
    }

    ip_addr_copy(estadoPing.enderecoDestinoPing, endereco_destino);
    estadoPing.numeroSequenciaPing = 0;
    estadoPing.respostaRecebida = false;

    raw_recv(estadoPing.ponteiroPcbIcmp, MonitorPing::tratarRespostaIcmpEstatico, this);
    raw_bind(estadoPing.ponteiroPcbIcmp, IP_ADDR_ANY);
    raw_connect(estadoPing.ponteiroPcbIcmp, &estadoPing.enderecoDestinoPing);

    return true;
}

bool MonitorPing::enviarPingInterno()
{
    struct pbuf *ponteiro_buffer = pbuf_alloc(PBUF_IP, sizeof(struct icmp_echo_hdr), PBUF_RAM);

    bool alocacao_falhou = ponteiro_buffer == nullptr;
    if (alocacao_falhou)
    {
        printf("MonitorPing: falha ao alocar pbuf ICMP.\n");
        return false;
    }

    struct icmp_echo_hdr *cabecalho_icmp = (struct icmp_echo_hdr *)ponteiro_buffer->payload;

    estadoPing.numeroSequenciaPing++;

    cabecalho_icmp->type = ICMP_ECHO;
    cabecalho_icmp->code = 0;
    cabecalho_icmp->chksum = 0;
    cabecalho_icmp->id = lwip_htons(estadoPing.identificadorPing);
    cabecalho_icmp->seqno = lwip_htons(estadoPing.numeroSequenciaPing);
    cabecalho_icmp->chksum = inet_chksum(cabecalho_icmp, sizeof(struct icmp_echo_hdr));

    estadoPing.respostaRecebida = false;
    estadoPing.instanteEnvioMicros = time_us_64();

    err_t codigo_envio = raw_send(estadoPing.ponteiroPcbIcmp, ponteiro_buffer);
    pbuf_free(ponteiro_buffer);

    bool envio_falhou = codigo_envio != ERR_OK;
    if (envio_falhou)
    {
        printf("MonitorPing: falha ao enviar ICMP (codigo=%d).\n", codigo_envio);
        return false;
    }

    return true;
}

bool MonitorPing::aguardarRespostaPing(uint32_t tempo_timeout_ms, double &latencia_ms)
{
    uint64_t instante_inicial_micros = time_us_64();
    uint64_t limite_tempo_micros = static_cast<uint64_t>(tempo_timeout_ms) * 1000ULL;

    while (true)
    {
        cyw43_arch_poll();
        sys_check_timeouts();

        bool resposta_foi_recebida = estadoPing.respostaRecebida;
        if (resposta_foi_recebida)
        {
            latencia_ms = static_cast<double>(estadoPing.ultimoTempoRespostaMicros) / 1000.0;
            return true;
        }

        uint64_t tempo_decorrido = time_us_64() - instante_inicial_micros;
        bool atingiu_limite = tempo_decorrido >= limite_tempo_micros;
        if (atingiu_limite)
        {
            break;
        }

        sleep_ms(MONITOR_PING_TEMPO_ESPERA_VERIFICACAO_MS);
    }

    return false;
}