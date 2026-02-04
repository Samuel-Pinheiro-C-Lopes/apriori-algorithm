#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int **table;        // Dados
char **labels;      // Nome dos itens
int tsize = 0;      // Número de transações
int isize = 0;      // Número de itens

// Trim whitespace /  newlines ---
void trim(char *s) {
    char *p = s;
    int l = strlen(p);
    while(l > 0 && (p[l-1] == '\n' || p[l-1] == '\r')) p[--l] = 0;
}

// Carregar dados do arquivo csv
void load_csv(const char *filename) {
    FILE *file = fopen(filename, "r");
    if (!file) {
        printf("Error: Could not open file %s\n", filename);
        exit(1);
    }

    char buffer[1024];
    
    // 1. Lê a primeira linha com metadados
    if (fgets(buffer, sizeof(buffer), file)) {
        trim(buffer);
        
        // Acha quantidade de itens
        int commas = 0;
        for (int i = 0; buffer[i]; i++) if (buffer[i] == ',') commas++;
        
        // Items = Commas (because TID is the first column, we skip it)
        isize = commas; 
        
        // Aloca os nomes
        labels = (char**) malloc(isize * sizeof(char*));
        
        // Parse
        char *token = strtok(buffer, ","); // Skip TID
        int col = 0;
        while ((token = strtok(NULL, ",")) && col < isize) {
            labels[col] = strdup(token); // Save label
            col++;
        }
    }

    // 2. Determina número de registros (transações)
    long data_start_pos = ftell(file);
    while (fgets(buffer, sizeof(buffer), file)) 
        tsize++;

    // 3. Aloca tabela de dados
    table = (int**) malloc(tsize * sizeof(int*));
    for (int i = 0; i < tsize; i++) 
        table[i] = (int*) malloc(isize * sizeof(int));

    // 4. Preenche com os dados
    fseek(file, data_start_pos, SEEK_SET); // Retorne ao começo
    int row = 0;
    while (fgets(buffer, sizeof(buffer), file)) {
        trim(buffer);
        char *token = strtok(buffer, ","); // Skip TID
        
        int col = 0;
        while ((token = strtok(NULL, ",")) && col < isize) {
            // Parse (sim = 1, nao = 0)
            if (strcmp(token, "sim") == 0) 
                table[row][col] = 1;
            else 
                table[row][col] = 0;
        
            col++;
        }
        
        row++;
    }

    fclose(file);
    printf("Itens carregados: %d ; Transações: %d .\n", isize, tsize);
}

int main(int argc, char *argv[]) {
    // valores padrão
    float supMin = 0.30f; // (SUPorte MINímo)
    float confMin = 0.70f; // (CONFiança MINíma)

    // 0. Receber parâmetros
    if (argc >= 3) {
        supMin = atof(argv[1]);
        confMin = atof(argv[2]);
        
        printf("Configuracao recebida via CLI: Sup=%.2f, Conf=%.2f\n", supMin, confMin);
    } else {
        printf("Argumentos nao detectados. Usando padroes: Sup=%.2f, Conf=%.2f\n", supMin, confMin);
        printf("Dica: Para mudar, execute: %s <suporte> <confianca>\n", argv[0]);
    }

    // ajustar baseado no formato
    if (supMin > 1.0) supMin /= 100.0;
    if (confMin > 1.0) confMin /= 100.0;

    // 1. Carregue a tabela
    load_csv("transactions.csv");

    // 2. Debug: Label <-> Index
    /*
    printf("\n--- Data Verification ---\n");
    printf("Index | Label\n");
    for(int i=0; i<isize; i++) {
        printf("  %d   | %s\n", i, labels[i]);
    }
    printf("-------------------------\n\n");
    */

    // 3. ALGORITMOS A PRIORI

    // resultado a ser exibido
    // pao tem suporte x
    // pao relaciona-se com ... com conf ..., com ... com conf ..., [...], com ... com conf ... . 
    // pao não tem suporte o bastante
    // pao tem confiança com ..., ..., [...], ... .
    typedef struct {
        int i;
        float iSup;
        float *iConfs;
    } ResultSet;

    int iRec[isize][2]; // (Item por RECorrência)
    float ISup[isize][2]; // (Item por SUPorte)
    int iRecI[isize][isize]; // (Item por RECorrência de Item)
    float iConfI[isize][isize]; // (Item por CONFiança de Item)

    ResultSet *results = (ResultSet*) malloc(isize * sizeof(ResultSet));

    // inicializa iRec (item por quantidade de aparições),
    // ISup (item por suporte) e
    // iConfI (item por confiança)
    for (int i = 0; i < isize; i++) {
        // inicializa item
        iRec[i][0] = i;
        ISup[i][0] = (float) i;
        
        // inicializa valores
        iRec[i][1] = 0; // contador começa com 0
        ISup[i][1] = -1.0; 
        
        // FIXED: Zero out the interaction matrix and confidence matrix
        for (int j = 0; j < isize; j++) {
            iRecI[i][j] = 0; // Critical: Start count at 0
            iConfI[i][j] = 0.0;
        }
    }

    // para cada item
    for (int i = 0; i < isize; i++) {
        // para cada transacao 
        for (int t = 0; t < tsize; t++) {
            if (table[t][i] != 1) continue;
            // se for uma ocorrencia
            iRec[i][1]++; // + 1 ocorrência
            for (int occ = 0; occ < isize; occ++) {
                // ignore a atual...
                if (occ == i) continue;
                // aqui o item atual foi comprado com outro
                if (table[t][occ]) iRecI[i][occ]++;
            }
        }
    }

    // calcular suporte
    for (int i = 0; i < isize; i++) 
        ISup[i][1] = (float) iRec[i][1]/tsize;
    

    // calcular confiança de cada item
    for (int i = 0; i < isize; i++) {
        // não tem suporte mínimo, nem calcule...
        // if (ISup[i][1] < supMin) continue; # OPTIMIZATION

        // calcular confiança do item "i"
        // para cada item "j"
        for (int j = 0; j < isize; j++) {        
            // impedir divisão por 0
            if (iRec[i][1] == 0) 
                iConfI[i][j] = 0.0;
            else
                // confiança de "i" -> "y" = 
                // quantas vezes "i" aparece com "j"
                // divido por quantas vezes "i" aparece
                iConfI[i][j] = (float) iRecI[i][j]/iRec[i][1];
        }
    }

    /// 4. Resultados
    for (int i = 0; i < isize; i++) {
        ResultSet r;
        r.i = i; 
        r.iSup = ISup[i][1]; 

        // Aloca resposta
        r.iConfs = (float*) malloc(isize * sizeof(float));

        for (int j = 0; j < isize; j++) {
            r.iConfs[j] = iConfI[i][j];
        }
        
        // copia estrutura
        results[i] = r; 
    }

    // 5. Saída 

    printf("\n--- RELATORIO FINAL ---\n");

    for (int i = 0; i < isize; i++) {
        // Retrieve data
        char* mainItem = labels[results[i].i];
        float support = results[i].iSup;

        // Check Support
        if (support < supMin) {
            // "pao não tem suporte o bastante"
            printf("%s nao tem suporte o bastante (%.2f < %.2f)\n", mainItem, support, supMin);
        } else {
            // "pao tem suporte x"
            printf("%s tem suporte %.2f\n", mainItem, support);
            
            // "pao relaciona-se com..."
            printf("%s relaciona-se ", mainItem);
            
            int first = 1; // Flag for formatting commas
            int hasRelations = 0;

            for (int j = 0; j < isize; j++) {
                // Skip self
                if (i == j) continue;

                float conf = results[i].iConfs[j];

                if (conf >= confMin) {
                    hasRelations = 1;
                    if (!first) printf(", ");
                    
                    // "... com [item] com conf [val]"
                    printf("com %s com conf %.2f", labels[j], conf);
                    first = 0;
                }
            }

            if (!hasRelations) 
                printf("com ninguem (nenhuma regra forte encontrada).");
            else printf(".");
            
            printf("\n");
        }
        printf("\n");
    }

    // 6. Limpeza

    for(int i = 0; i < isize; i++) {
        free(results[i].iConfs); 
    }

    free(results); 

    for (int i = 0; i < tsize; i++) free(table[i]);
    free(table);
    for (int i = 0; i < isize; i++) free(labels[i]);
    free(labels);

    return 0;
}