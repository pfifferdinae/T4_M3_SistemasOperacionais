// ============================================================================
// UNIVALI - Ciência da Computação - Sistemas Operacionais (Prof. Michael D. C. Alves)
// Trabalho M3 - Simulação de Gerenciamento de Arquivos Abertos e Acesso Concorrente
// Equipe: Juliana Varela, Dinaê Pfiffer e Daniel Ueler de Brito
//
// Compilar: g++ -std=c++17 -Wall -o simulacao main.cpp
// Executar: ./simulacao [incremento_P1] [incremento_P2] [valor_inicial]
//           (padrão: 50 30 100)
// ============================================================================
#include <iostream>
#include <fstream>
#include <iomanip>
#include <string>
#include <vector>
#include <map>
#include <cstdlib>

using namespace std;

const string ARQUIVO = "dados.txt";

// ----------------------------------------------------------------------------
// 1) Tabela de arquivos abertos e descritores de arquivo (FD)
//    Cada processo possui sua própria numeração de FD (0, 1 e 2 são reservados
//    para stdin, stdout e stderr; o primeiro FD livre é o 3), como no Unix.
// ----------------------------------------------------------------------------
struct EntradaFD {
    int pid;
    int fd;
    string caminho;
    bool aberta;
};

class TabelaArquivos {
    vector<EntradaFD> entradas;
    map<int, int> proximoFd;   // próximo FD livre de cada PID

    EntradaFD* buscar(int pid, int fd) {
        for (auto &e : entradas)
            if (e.pid == pid && e.fd == fd && e.aberta) return &e;
        return nullptr;
    }
public:
    // Equivalente simplificado a open(): devolve um novo FD para o processo.
    int sys_open(int pid, const string &caminho) {
        if (!proximoFd.count(pid)) proximoFd[pid] = 3;
        int fd = proximoFd[pid]++;
        entradas.push_back({pid, fd, caminho, true});
        return fd;
    }
    // Equivalente simplificado a close(): invalida o FD.
    bool sys_close(int pid, int fd) {
        EntradaFD *e = buscar(pid, fd);
        if (!e) return false;
        e->aberta = false;
        return true;
    }
    // Equivalente simplificado a read(): lê o inteiro armazenado no arquivo.
    bool sys_read(int pid, int fd, int &valor) {
        EntradaFD *e = buscar(pid, fd);
        if (!e) return false;                 // FD inválido (EBADF)
        ifstream in(e->caminho);
        if (!(in >> valor)) return false;
        return true;
    }
    // Equivalente simplificado a write(): sobrescreve o conteúdo do arquivo.
    bool sys_write(int pid, int fd, int valor) {
        EntradaFD *e = buscar(pid, fd);
        if (!e) return false;
        ofstream out(e->caminho, ios::trunc);
        out << valor << "\n";
        return out.good();
    }
};

// ----------------------------------------------------------------------------
// 2) Mecanismo simplificado de exclusão mútua (lock binário)
// ----------------------------------------------------------------------------
struct Lock {
    bool ocupado = false;
    int dono = -1;
    bool tentarAdquirir(int pid) {
        if (ocupado) return false;            // já pertence a outro processo
        ocupado = true;
        dono = pid;
        return true;
    }
    void liberar(int pid) {
        if (ocupado && dono == pid) { ocupado = false; dono = -1; }
    }
};

// ----------------------------------------------------------------------------
// 3) Processo simulado e seu estado de execução (mantido entre as chamadas)
// ----------------------------------------------------------------------------
enum class Etapa { ABRIR, LER, ATUALIZAR, ESCREVER, LIBERAR, FINALIZAR, FINALIZADO };
enum class Resultado { EXECUTOU, BLOQUEADO, CONCLUIDO };

struct Processo {
    int pid;
    string nome;
    int incremento;
    Etapa etapa = Etapa::ABRIR;   // próxima etapa a executar
    int fd = -1;                  // descritor de arquivo do processo
    int valorLocal = 0;           // variável local (cópia do valor lido)
};

static int passoGlobal = 0;

void registrar(const Processo &p, const string &operacao, const string &valor) {
    cout << "  " << setw(2) << ++passoGlobal << "   "
         << p.nome << " (PID " << p.pid << ", FD " << setw(2) << (p.fd < 0 ? 0 : p.fd) << ")  "
         << left << setw(46) << operacao << right << " " << valor << "\n";
}

// ----------------------------------------------------------------------------
// 4) FUNÇÃO OBRIGATÓRIA: executa UMA etapa do processo por chamada.
//    O estado (p.etapa, p.valorLocal, p.fd) persiste entre as chamadas, o que
//    permite intercalar P1 e P2 livremente. É usada nos DOIS cenários; o
//    parâmetro 'sincronizado' ativa a obtenção/liberação do lock.
// ----------------------------------------------------------------------------
Resultado executarEtapa(Processo &p, TabelaArquivos &tab, Lock &lock, bool sincronizado) {
    switch (p.etapa) {

    case Etapa::ABRIR:
        p.fd = tab.sys_open(p.pid, ARQUIVO);
        registrar(p, "open(\"" + ARQUIVO + "\")", "-> fd=" + to_string(p.fd));
        p.etapa = Etapa::LER;
        return Resultado::EXECUTOU;

    case Etapa::LER: {
        if (sincronizado) {
            if (!lock.tentarAdquirir(p.pid)) {
                registrar(p, "tenta obter o bloqueio (ocupado por PID " + to_string(lock.dono) + ")",
                          "BLOQUEADO");
                return Resultado::BLOQUEADO;      // não avança de etapa
            }
            registrar(p, "obtém o bloqueio (lock)", "");
        }
        int v = 0;
        tab.sys_read(p.pid, p.fd, v);
        p.valorLocal = v;                         // guarda em variável local
        registrar(p, "read(fd=" + to_string(p.fd) + ") -> variável local", to_string(v));
        p.etapa = Etapa::ATUALIZAR;
        return Resultado::EXECUTOU;
    }

    case Etapa::ATUALIZAR:
        p.valorLocal += p.incremento;             // só altera a cópia local
        registrar(p, "calcula (local) valor + " + to_string(p.incremento), to_string(p.valorLocal));
        p.etapa = Etapa::ESCREVER;
        return Resultado::EXECUTOU;

    case Etapa::ESCREVER:
        tab.sys_write(p.pid, p.fd, p.valorLocal);
        registrar(p, "write(fd=" + to_string(p.fd) + ") -> arquivo", to_string(p.valorLocal));
        p.etapa = sincronizado ? Etapa::LIBERAR : Etapa::FINALIZAR;
        return Resultado::EXECUTOU;

    case Etapa::LIBERAR: {                        // só ocorre no cenário B
        lock.liberar(p.pid);
        registrar(p, "libera o bloqueio (unlock)", "");
        p.etapa = Etapa::FINALIZAR;
        return Resultado::EXECUTOU;
    }

    case Etapa::FINALIZAR:
        tab.sys_close(p.pid, p.fd);
        registrar(p, "close(fd=" + to_string(p.fd) + ") -> operação concluída", "");
        p.etapa = Etapa::FINALIZADO;
        return Resultado::CONCLUIDO;

    case Etapa::FINALIZADO:
        break;
    }
    return Resultado::CONCLUIDO;
}

// ----------------------------------------------------------------------------
// 5) Execução de um cenário: escalonador que intercala P1 e P2 (uma etapa de
//    cada por rodada, sempre na ordem P1, P2). A ordem é IDÊNTICA nos dois
//    cenários; a única diferença é o uso do lock.
// ----------------------------------------------------------------------------
int executarCenario(const string &titulo, bool sincronizado, int inicial, int inc1, int inc2) {
    cout << "\n==============================================================\n"
         << titulo << "\n"
         << "==============================================================\n";

    { ofstream f(ARQUIVO, ios::trunc); f << inicial << "\n"; }   // prepara dados.txt

    TabelaArquivos tab;
    Lock lock;
    Processo p1{1001, "P1", inc1};
    Processo p2{1002, "P2", inc2};
    vector<Processo*> procs = {&p1, &p2};
    passoGlobal = 0;

    cout << "  Valor inicial de " << ARQUIVO << ": " << inicial << "\n";
    cout << "  Passo Processo               Operação                                        Valor\n";

    int rodada = 0;
    while (p1.etapa != Etapa::FINALIZADO || p2.etapa != Etapa::FINALIZADO) {
        cout << "  --- rodada " << ++rodada << " ---\n";
        for (Processo *p : procs)
            if (p->etapa != Etapa::FINALIZADO)
                executarEtapa(*p, tab, lock, sincronizado);
    }

    int final_ = 0;
    ifstream in(ARQUIVO); in >> final_;
    int esperado = inicial + inc1 + inc2;
    cout << "\n  Valor final em " << ARQUIVO << ": " << final_ << "\n"
         << "  Valor esperado (" << inicial << " + " << inc1 << " + " << inc2 << "): " << esperado << "\n"
         << "  Resultado: " << (final_ == esperado ? "CONSISTENTE" :
                  "INCONSISTENTE -> condição de corrida (atualização perdida)") << "\n";
    return final_;
}

int main(int argc, char *argv[]) {
    int inc1 = 50, inc2 = 30, inicial = 100;
    if (argc >= 3) { inc1 = atoi(argv[1]); inc2 = atoi(argv[2]); }
    if (argc >= 4) inicial = atoi(argv[3]);

    cout << "SIMULAÇÃO DE ACESSO CONCORRENTE A UM ARQUIVO COMPARTILHADO\n"
         << "P1 soma " << inc1 << " | P2 soma " << inc2 << " | valor inicial " << inicial << "\n";

    executarCenario("SITUAÇÃO A - ACESSO SEM SINCRONIZAÇÃO", false, inicial, inc1, inc2);
    executarCenario("SITUAÇÃO B - ACESSO COM EXCLUSÃO MÚTUA", true, inicial, inc1, inc2);
    return 0;
}
