# Trabalho M3 – Simulação de Gerenciamento de Arquivos Abertos e Acesso Concorrente

UNIVALI – Ciência da Computação – Sistemas Operacionais (Prof. Michael D. C. Alves)
Equipe: Juliana Varela, Dinaê Pfiffer e Daniel Ueler de Brito

## Compilar e executar
```
g++ -std=c++17 -Wall -o simulacao main.cpp
./simulacao              # P1 soma 50, P2 soma 30, valor inicial 100
./simulacao 50 30 100    # parâmetros: incremento P1, incremento P2, valor inicial
```
O programa cria/recria o arquivo `dados.txt` em cada cenário e imprime o log das operações.

## Estrutura
- `TabelaArquivos`: tabela de arquivos abertos com FDs por processo (`sys_open`, `sys_close`, `sys_read`, `sys_write`).
- `Lock`: exclusão mútua simplificada (lock binário).
- `Processo`: PID, incremento, FD, valor local e etapa atual.
- `executarEtapa()`: função obrigatória; executa uma etapa por chamada (open → read → update → write → [unlock] → close), mantendo o estado entre chamadas. Usada nos dois cenários.
- `executarCenario()`: escalonador que intercala P1 e P2 (P1, P2, P1, P2...).
