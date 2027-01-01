#pragma once

// ============================================================================
// ESTADO DE SESSAO: voltar tudo ao ponto de partida
// ============================================================================
// O jogo guarda estado em globais e em `static` de dentro de funcao: cronometros, filas, "ultimo
// valor visto". Trocar de mundo nao zera tudo isso, entao uma cena do modo de verificacao herdaria os
// cronometros da cena anterior e a imagem dela mudaria conforme a ordem em que rodou.
//
// Quem cria um estado desses registra com UMA linha logo depois da variavel:
//
//     static float warn_timer = 0.0f;
//     SESSION_STATE(warn_timer);
//
// Serve para global e para `static` local, de qualquer tipo que se copie com `=`. O jogo normal nunca
// chama session_state_restore(), entao registrar nao muda nada nele.
//
// NAO registrar cache que nao depende da partida (textura, malha, fonte) nem dono de recurso da GPU:
// copiar o identificador de volta apontaria para algo ja liberado.

class SessionEntryBase {
public:
    virtual void capture() = 0;
    virtual void restore() = 0;

protected:
    SessionEntryBase();
    ~SessionEntryBase() = default;
};

template <class T>
class SessionEntry final : public SessionEntryBase {
public:
    explicit SessionEntry(T& variable) : m_variable(variable), m_initial(variable) {}
    void capture() override { m_initial = m_variable; }
    void restore() override { m_variable = m_initial; }

private:
    T& m_variable;
    T m_initial;
};

#define SESSION_STATE(variable) static SessionEntry session_entry_##variable(variable)

// O estado de agora passa a ser o "inicial". Chamado uma vez, com o jogo ja aberto e os configs lidos.
// O que so' for registrado depois disso usa o valor de nascenca.
void session_state_capture();

// Devolve cada variavel registrada ao valor inicial.
void session_state_restore();
