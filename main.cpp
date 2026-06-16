#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <iomanip>
#include <cstring>
#include <cstdint>
#include <algorithm>
#include <sstream>

using namespace std;

// ========== ESTRUTURAS ==========
struct FAT16BootSector {
    uint16_t bytesPerSector;
    uint8_t sectorsPerCluster;
    uint16_t reservedSectors;
    uint8_t numFATs;
    uint16_t maxRootDirEntries;
    uint16_t totalSectors;
    uint16_t sectorsPerFAT;
    uint32_t rootDirOffset; // Campo calculado
    uint32_t dataAreaOffset; // Campo calculado
};

struct DirectoryEntry {
    char filename[8];
    char extension[3];
    uint8_t attributes;
    uint8_t reserved[10];
    uint16_t time;
    uint16_t date;
    uint16_t startCluster;
    uint32_t fileSize;
};

// ========== FUNÇÕES AUXILIARES ==========
string cleanString(const char* str, size_t maxLen) {
    string result;
    for (size_t i = 0; i < maxLen; ++i) {
        unsigned char c = str[i];
        if (c == ' ' || c == '\0') break;
        if (c >= 32 && c <= 126) result.push_back(c);
    }
    return result;
}

string getFullName(const DirectoryEntry &entry) {
    string name = cleanString(entry.filename, 8);
    string ext = cleanString(entry.extension, 3);
    if (!ext.empty()) return name + "." + ext;
    return name;
}

void parseFileName(const string &input, string &name, string &ext) {
    size_t dotPos = input.find_last_of('.');
    if (dotPos != string::npos) {
        name = input.substr(0, dotPos);
        ext = input.substr(dotPos + 1);
    } else {
        name = input;
        ext = "";
    }
    
    transform(name.begin(), name.end(), name.begin(), ::toupper);
    transform(ext.begin(), ext.end(), ext.begin(), ::toupper);
    
    if (name.size() > 8) name = name.substr(0, 8);
    if (ext.size() > 3) ext = ext.substr(0, 3);
}

// Calcula o offset do primeiro byte de um cluster (Cluster 2 é o primeiro cluster de dados)
uint32_t getClusterOffset(const FAT16BootSector &bs, uint16_t cluster) {
    if (cluster < 2) return 0; // Cluster inválido
    uint32_t clusterSize = bs.bytesPerSector * bs.sectorsPerCluster;
    // O offset é o início da Área de Dados, mais o número do cluster (menos 2) vezes o tamanho do cluster
    return bs.dataAreaOffset + (cluster - 2) * clusterSize;
}

// ========== LEITURA DA FAT ==========
vector<uint16_t> readFAT(const string &diskPath, const FAT16BootSector &bs) {
    uint32_t fatSize = bs.sectorsPerFAT * bs.bytesPerSector;
    vector<uint16_t> fat(fatSize / 2);
    uint32_t fatOffset = bs.reservedSectors * bs.bytesPerSector;

    ifstream img(diskPath, ios::binary);
    if (!img) {
        cerr << "Erro fatal: não foi possível abrir a imagem do disco para ler a FAT.\n";
        return {};
    }

    img.seekg(fatOffset);
    img.read((char*)fat.data(), fatSize);
    img.close();

    return fat;
}

// ========== LEITURA DO BOOT SECTOR ==========
FAT16BootSector readBootSector(const string &diskPath) {
    FAT16BootSector bs = {};
    ifstream img(diskPath, ios::binary);
    
    if (!img) {
        cerr << "Erro fatal: não foi possível reabrir a imagem do disco: " << diskPath << "\n";
        exit(1);
    }
    
    // Leitura dos campos relevantes do Boot Sector
    img.seekg(11);
    img.read((char*)&bs.bytesPerSector, 2);
    img.read((char*)&bs.sectorsPerCluster, 1);
    img.read((char*)&bs.reservedSectors, 2);
    img.read((char*)&bs.numFATs, 1);
    img.read((char*)&bs.maxRootDirEntries, 2);
    img.read((char*)&bs.totalSectors, 2);
    img.seekg(22);
    img.read((char*)&bs.sectorsPerFAT, 2);
    
    // Cálculo do offset da área de diretório raiz
    bs.rootDirOffset = (bs.reservedSectors + bs.numFATs * bs.sectorsPerFAT) * bs.bytesPerSector;
    
    // Cálculo do offset da área de dados (primeiro cluster de dados - Cluster 2)
    uint32_t rootDirSize = bs.maxRootDirEntries * sizeof(DirectoryEntry);
    bs.dataAreaOffset = bs.rootDirOffset + rootDirSize;
    
    img.close();
    return bs;
}

// ========== LEITURA DO DIRETÓRIO RAIZ ==========
vector<DirectoryEntry> readRootDirectory(const string &diskPath, const FAT16BootSector &bs) {
    vector<DirectoryEntry> entries;
    ifstream img(diskPath, ios::binary);
    
    if (!img) {
        cerr << "Erro ao abrir a imagem do disco para ler o diretório.\n";
        return entries;
    }
    
    img.seekg(bs.rootDirOffset);
    for (int i = 0; i < bs.maxRootDirEntries; ++i) {
        DirectoryEntry entry;
        img.read((char*)&entry, sizeof(DirectoryEntry));
        
        unsigned char firstByte = static_cast<unsigned char>(entry.filename[0]);
        if (firstByte == 0x00) break; 
        if (firstByte != 0xE5 && (entry.attributes & 0x0F) != 0x0F) { 
            entries.push_back(entry);
        }
    }
    
    img.close();
    return entries;
}

// ========== LISTAR ARQUIVOS & MOSTRAR ATRIBUTOS (Omitidos para brevidade, são os mesmos) ==========
void listFiles(const vector<DirectoryEntry> &entries) {
    cout << "\n========== ARQUIVOS NO DIRETÓRIO RAIZ ==========\n";
    cout << left << setw(15) << "NOME" << setw(12) << "TAMANHO" << "CLUSTER" << "ATRIBUTOS\n";
    cout << string(60, '-') << "\n";
    
    for (const auto &entry : entries) {
        string fullName = getFullName(entry);
        
        if (entry.attributes & 0x08) continue; // Ignora Volume Label

        cout << left << setw(15) << fullName 
             << setw(12) << (to_string(entry.fileSize) + " bytes")
             << setw(8) << entry.startCluster;
        
        if (entry.attributes & 0x01) cout << "R"; 
        if (entry.attributes & 0x02) cout << "H"; 
        if (entry.attributes & 0x04) cout << "S"; 
        if (entry.attributes & 0x10) cout << "D"; 
        if (entry.attributes & 0x20) cout << "A"; 
        
        cout << "\n";
    }
    cout << string(60, '-') << "\n";
}

void showAttributes(const DirectoryEntry &entry) {
    string fullName = getFullName(entry);
    
    cout << "\n========== METADADOS DO ARQUIVO ==========\n";
    cout << "Nome: " << fullName << "\n";
    cout << "Tamanho: " << entry.fileSize << " bytes\n";
    cout << "Cluster inicial: " << entry.startCluster << "\n";
    
    cout << "Atributos: ";
    if (entry.attributes & 0x01) cout << "Somente-leitura ";
    if (entry.attributes & 0x02) cout << "Oculto ";
    if (entry.attributes & 0x04) cout << "Sistema ";
    if (entry.attributes & 0x08) cout << "Volume ";
    if (entry.attributes & 0x10) cout << "Diretório ";
    if (entry.attributes & 0x20) cout << "Arquivo ";
    if (!(entry.attributes & 0x3F)) cout << "Nenhum";
    cout << "\n==========================================\n";
}

// ========== FUNÇÃO LER CONTEÚDO DO ARQUIVO (FAT-CHAINING) ==========
void readFileContent(const string &diskPath, const FAT16BootSector &bs, const DirectoryEntry &entry) {
    if (entry.attributes & 0x10) { 
        cout << "Erro: Esta é uma entrada de diretório, não um arquivo regular.\n";
        return;
    }
    if (entry.startCluster < 2 || entry.fileSize == 0) {
        cout << "Aviso: Arquivo vazio ou cluster inicial inválido.\n";
        return;
    }
    
    ifstream img(diskPath, ios::binary);
    if (!img) {
        cerr << "Erro ao abrir a imagem do disco para leitura de conteúdo.\n";
        return;
    }
    
    // 1. Carrega a FAT para seguir a cadeia
    vector<uint16_t> fat = readFAT(diskPath, bs);
    if (fat.empty()) {
        img.close();
        return;
    }

    uint32_t clusterSize = bs.bytesPerSector * bs.sectorsPerCluster;
    
    // Buffer para armazenar o conteúdo exato do arquivo
    vector<char> fileContent;
    fileContent.reserve(entry.fileSize); // Reserva o tamanho total do arquivo
    
    uint16_t currentCluster = entry.startCluster;
    uint32_t bytesRead = 0;
    
    cout << "\n[DEBUG] Cluster Size: " << clusterSize << " bytes. Cadeia de clusters: ";

    // 2. Itera sobre a cadeia de clusters enquanto houver bytes para ler
    while (currentCluster >= 0x0002 && currentCluster < 0xFFF8 && bytesRead < entry.fileSize) {
        
        cout << currentCluster << " -> "; // DEBUG: Mostra o cluster atual

        uint32_t currentOffset = getClusterOffset(bs, currentCluster);
        
        // Calcula os bytes que restam do arquivo
        uint32_t remainingBytes = entry.fileSize - bytesRead;
        
        // Define o volume de leitura: o mínimo entre o tamanho total do cluster e os bytes restantes do arquivo.
        size_t bytesToRead = min(clusterSize, remainingBytes);

        vector<char> clusterBuffer(bytesToRead);
        
        img.seekg(currentOffset);
        img.read(clusterBuffer.data(), bytesToRead);

        if (img.gcount() == bytesToRead) {
            // Adiciona exatamente os bytes lidos ao vetor final
            fileContent.insert(fileContent.end(), clusterBuffer.begin(), clusterBuffer.end());
            bytesRead += bytesToRead;
        } else {
            cerr << "Aviso: Leitura incompleta do cluster " << currentCluster << ". Interrompendo.\n";
            break;
        }

        // Se já lemos todos os bytes do arquivo, interrompe
        if (bytesRead >= entry.fileSize) break;
        
        // Obtém o próximo cluster da FAT
        if (currentCluster < fat.size()) {
            currentCluster = fat[currentCluster];
        } else {
            cerr << "Erro: Cluster fora dos limites da FAT.\n";
            break;
        }
    }
    
    cout << "[EOF/STOP]\n";
    img.close();
    
    // 3. Exibe o conteúdo exato lido
    cout << "\n========== CONTEÚDO DO ARQUIVO: " << getFullName(entry) << " ==========\n";
    // Nota: cout.write é usado para dados binários/arbitrários para evitar problemas com caracteres nulos.
    cout.write(fileContent.data(), fileContent.size());
    cout << "\n=================================================================\n";
}

// ========== RENOMEAR ARQUIVO ==========
bool renameFile(const string &diskPath, const FAT16BootSector &bs, const string &oldNameInput, const string &newNameInput) {
    fstream disk(diskPath, ios::in | ios::out | ios::binary);
    if (!disk) {
        cerr << "Erro ao abrir a imagem do disco.\n";
        return false;
    }
    
    string targetUpper = oldNameInput;
    transform(targetUpper.begin(), targetUpper.end(), targetUpper.begin(), ::toupper);
    
    disk.seekg(bs.rootDirOffset);
    for (int i = 0; i < bs.maxRootDirEntries; ++i) {
        DirectoryEntry entry;
        streampos currentPos = disk.tellg(); 
        disk.read((char*)&entry, sizeof(DirectoryEntry));
        
        unsigned char firstByte = static_cast<unsigned char>(entry.filename[0]);
        if (firstByte == 0x00) break;
        if (firstByte == 0xE5 || (entry.attributes & 0x0F) == 0x0F) continue; 
        
        string fullName = getFullName(entry);
        transform(fullName.begin(), fullName.end(), fullName.begin(), ::toupper);
        
        if (targetUpper == fullName) {
            string newName, newExt;
            parseFileName(newNameInput, newName, newExt);
            
            if (newName.empty()) {
                cerr << "Erro: Novo nome do arquivo não pode ser vazio.\n";
                disk.close();
                return false;
            }
            newName.resize(8, ' ');
            newExt.resize(3, ' ');
            
            disk.seekp(currentPos);
            
            memcpy(entry.filename, newName.data(), 8);
            memcpy(entry.extension, newExt.data(), 3);
            
            disk.write((char*)&entry, sizeof(DirectoryEntry));
            
            cout << "Arquivo renomeado para: " << getFullName(entry) << "\n";
            disk.close();
            return true;
        }
    }
    
    disk.close();
    cout << "Arquivo '" << oldNameInput << "' não encontrado.\n";
    return false;
}

// ========== APAGAR ARQUIVO ==========
bool deleteFile(const string &diskPath, const FAT16BootSector &bs, const string &targetNameInput) {
    fstream disk(diskPath, ios::in | ios::out | ios::binary);
    if (!disk) {
        cerr << "Erro ao abrir a imagem do disco.\n";
        return false;
    }
    
    string targetUpper = targetNameInput;
    transform(targetUpper.begin(), targetUpper.end(), targetUpper.begin(), ::toupper);
    
    disk.seekg(bs.rootDirOffset);
    for (int i = 0; i < bs.maxRootDirEntries; ++i) {
        DirectoryEntry entry;
        streampos currentPos = disk.tellg();
        disk.read((char*)&entry, sizeof(DirectoryEntry));
        
        unsigned char firstByte = static_cast<unsigned char>(entry.filename[0]);
        if (firstByte == 0x00) break;
        if (firstByte == 0xE5 || (entry.attributes & 0x0F) == 0x0F) continue;
        
        string fullName = getFullName(entry);
        transform(fullName.begin(), fullName.end(), fullName.begin(), ::toupper);
        
        if (targetUpper == fullName) {
            
            // 1. LIMPAR ENTRADAS NA FAT
            // TODO: Aqui deve-se ler a FAT, seguir a cadeia a partir de entry.startCluster
            // e zerar (0x0000) todas as entradas pertencentes a este arquivo.
            
            // 2. MARCAR ENTRADA DO DIRETÓRIO COMO APAGADA
            disk.seekp(currentPos);
            char del = (char)0xE5;
            disk.write(&del, 1);
            
            cout << "Arquivo '" << targetNameInput << "' apagado com sucesso (Atenção: FAT não zerada).\n";
            disk.close();
            return true;
        }
    }
    
    disk.close();
    cout << "Arquivo não encontrado.\n";
    return false;
}

// ========== INSERIR ARQUIVO (Completo para Multi-Cluster) ==========
bool insertFile(const string &diskPath, const FAT16BootSector &bs, const string &externalFilename, const string &newName) {
    ifstream extFile(externalFilename, ios::binary | ios::ate);
    if (!extFile) {
        cerr << "Erro ao abrir o arquivo externo: " << externalFilename << " (Verifique se está no mesmo diretório).\n";
        return false;
    }
    
    uint32_t size = extFile.tellg();
    if (size == 0) {
        cerr << "Erro: Arquivo externo está vazio.\n";
        extFile.close();
        return false;
    }
    extFile.seekg(0);
    
    vector<char> buffer(size);
    extFile.read(buffer.data(), size);
    extFile.close();
    
    fstream disk(diskPath, ios::in | ios::out | ios::binary);
    if (!disk) {
        cerr << "Erro ao abrir a imagem do disco.\n";
        return false;
    }
    
    string filename, extension;
    parseFileName(newName, filename, extension);
    
    // --- FAT Load & Cluster Calculation ---
    uint32_t fatSize = bs.sectorsPerFAT * bs.bytesPerSector;
    vector<uint16_t> fat(fatSize / 2);
    uint32_t fatOffset = bs.reservedSectors * bs.bytesPerSector;
    
    disk.seekg(fatOffset);
    disk.read((char*)fat.data(), fatSize);
    
    uint32_t clusterSize = bs.bytesPerSector * bs.sectorsPerCluster;
    // Cálculo de teto: (size + clusterSize - 1) / clusterSize
    uint32_t requiredClusters = (size + clusterSize - 1) / clusterSize; 
    
    vector<uint16_t> allocatedClusters;
    uint16_t currentClusterSearch = 2; // Começa a busca do Cluster 2
    
    // 1. Encontra e aloca todos os clusters necessários
    for (uint32_t count = 0; count < requiredClusters; ++count) {
        uint16_t foundCluster = 0;
        for (uint16_t i = currentClusterSearch; i < fat.size(); ++i) {
            if (fat[i] == 0x0000) {
                foundCluster = i;
                currentClusterSearch = i + 1; // Otimização: Começa a próxima busca após o cluster encontrado
                break;
            }
        }
        
        if (foundCluster < 2) {
            cerr << "Erro: Espaço insuficiente no disco (FAT cheia).\n";
            // Em caso de falha de alocação, os clusters já alocados deveriam ser limpos.
            disk.close();
            return false;
        }
        allocatedClusters.push_back(foundCluster);
    }

    if (allocatedClusters.empty()) {
        cerr << "Erro de lógica: Nenhum cluster alocado.\n";
        disk.close();
        return false;
    }
    
    uint16_t startCluster = allocatedClusters[0];
    
    // 2. Cria a cadeia de clusters (FAT Chaining)
    for (size_t i = 0; i < allocatedClusters.size(); ++i) {
        uint16_t clusterIndex = allocatedClusters[i];
        // O último cluster da cadeia deve apontar para EOF (0xFFFF)
        uint16_t nextCluster = (i == allocatedClusters.size() - 1) ? 0xFFFF : allocatedClusters[i + 1];
        
        // Atualiza a FAT localmente
        fat[clusterIndex] = nextCluster;
    }
    
    // 3. Escreve a FAT atualizada de volta para o disco (incluindo todas as cópias)
    for (int fatNum = 0; fatNum < bs.numFATs; ++fatNum) {
        uint32_t currentFatOffset = bs.reservedSectors * bs.bytesPerSector + fatNum * fatSize;
        disk.seekp(currentFatOffset);
        disk.write((char*)fat.data(), fatSize);
    }
    
    // 4. Escreve o conteúdo do arquivo na área de dados, cluster por cluster
    uint32_t bytesWritten = 0;

    cout << "[DEBUG] Escrevendo arquivo em " << allocatedClusters.size() << " clusters: ";

    for (uint16_t cluster : allocatedClusters) {
        cout << cluster << " ";
        uint32_t dataOffset = getClusterOffset(bs, cluster);
        disk.seekp(dataOffset);
        
        // Determina quantos bytes restam no buffer para o cluster atual
        size_t bytesToWrite = min((uint32_t)clusterSize, size - bytesWritten);
        
        disk.write(buffer.data() + bytesWritten, bytesToWrite);
        
        bytesWritten += bytesToWrite;
        if (bytesWritten >= size) break;
    }
    cout << "\n";
    
    // 5. Encontra uma entrada livre no diretório raiz e a preenche
    disk.seekg(bs.rootDirOffset);
    bool entryFound = false;

    for (int i = 0; i < bs.maxRootDirEntries; ++i) {
        DirectoryEntry entry;
        streampos currentPos = disk.tellg();
        disk.read((char*)&entry, sizeof(DirectoryEntry));
        
        unsigned char firstByte = static_cast<unsigned char>(entry.filename[0]);
        if (firstByte == 0x00 || firstByte == 0xE5) {
            
            DirectoryEntry newEntry = {};
            
            filename.resize(8, ' ');
            extension.resize(3, ' ');
            
            // Prepara a nova entrada
            memcpy(newEntry.filename, filename.data(), 8);
            memcpy(newEntry.extension, extension.data(), 3);
            newEntry.fileSize = size;
            newEntry.startCluster = startCluster;
            newEntry.attributes = 0x20; // Arquivo normal (Archive)
            
            // Escreve a entrada no diretório
            disk.seekp(currentPos);
            disk.write((char*)&newEntry, sizeof(DirectoryEntry));
            
            cout << "Arquivo inserido: " << getFullName(newEntry) << " (" << size << " bytes) no cluster inicial: " << startCluster << "\n";
            entryFound = true;
            break;
        }
    }

    if (!entryFound) {
        cerr << "Erro: Sem espaço no diretório raiz. A alocação de clusters na FAT deve ser revertida.\n";
        disk.close();
        return false;
    }
    
    disk.close();
    return true;
}

// ========== BUSCAR ENTRADA POR NOME (Omitido para brevidade, é o mesmo) ==========
DirectoryEntry* findEntry(vector<DirectoryEntry> &entries, const string &targetName) {
    string targetUpper = targetName;
    transform(targetUpper.begin(), targetUpper.end(), targetUpper.begin(), ::toupper);
    
    for (auto &entry : entries) {
        if ((entry.attributes & 0x0F) == 0x0F || (entry.attributes & 0x08)) continue;

        string fullName = getFullName(entry);
        transform(fullName.begin(), fullName.end(), fullName.begin(), ::toupper);
        
        if (targetUpper == fullName) {
            return &entry;
        }
        
        size_t dotPos = targetUpper.find_last_of('.');
        if (dotPos == string::npos) {
            string nameOnly = cleanString(entry.filename, 8);
            transform(nameOnly.begin(), nameOnly.end(), nameOnly.begin(), ::toupper);
            if (targetUpper == nameOnly) {
                return &entry;
            }
        }
    }
    return nullptr;
}

// ========== MAIN ==========
int main() {
    string diskPath;
    
    cout << "========== FAT16 FILE SYSTEM MANAGER ==========\n";
    cout << "Digite o NOME do arquivo da imagem do disco FAT16 (e.g., disk.img): ";
    getline(cin, diskPath);
    
    diskPath.erase(remove(diskPath.begin(), diskPath.end(), '\"'), diskPath.end());
    diskPath.erase(0, diskPath.find_first_not_of(" \t\n\r"));
    diskPath.erase(diskPath.find_last_not_of(" \t\n\r") + 1);
    
    ifstream testFile(diskPath, ios::binary);
    if (!testFile) {
        cerr << "Erro: Arquivo '" << diskPath << "' não encontrado ou inacessível no diretório atual.\n";
        return 1;
    }
    testFile.close();
    
    FAT16BootSector bs = readBootSector(diskPath);
    vector<DirectoryEntry> entries = readRootDirectory(diskPath, bs);
    
    cout << "\nImagem '" << diskPath << "' carregada com sucesso!\n";
    cout << "Bytes por setor: " << bs.bytesPerSector << "\n";
    cout << "Setores por cluster: " << (int)bs.sectorsPerCluster << "\n";
    cout << "Máximo de entradas no diretório raiz: " << bs.maxRootDirEntries << "\n";
    
    int opcao;
    do {
        cout << "\n========== MENU FAT16 ==========\n";
        cout << "1. Listar arquivos\n";
        cout << "2. Ler conteúdo de um arquivo\n";
        cout << "3. Inserir novo arquivo\n";
        cout << "4. Apagar arquivo\n";
        cout << "5. Renomear arquivo\n";
        cout << "6. Ver metadados de um arquivo\n";
        cout << "0. Sair\n";
        cout << "================================\n";
        cout << "Escolha: ";
        
        if (!(cin >> opcao)) {
            cerr << "Entrada inválida. Saindo...\n";
            break;
        }
        cin.ignore(); 
        
        if (opcao == 1) {
            entries = readRootDirectory(diskPath, bs);
            listFiles(entries);
        }
        else if (opcao == 2) {
            string nome;
            cout << "Nome do arquivo a ler: ";
            getline(cin, nome);
            
            DirectoryEntry* entry = findEntry(entries, nome);
            if (entry) {
                readFileContent(diskPath, bs, *entry);
            } else {
                cout << "Arquivo não encontrado.\n";
            }
        }
        else if (opcao == 3) {
            string arq, nome;
            cout << "Nome do arquivo EXTERNO a inserir (e.g., meu_doc.txt): ";
            getline(cin, arq);
            cout << "Nome no FAT16 (máx 8.3): ";
            getline(cin, nome);
            
            arq.erase(remove(arq.begin(), arq.end(), '\"'), arq.end());
            arq.erase(0, arq.find_first_not_of(" \t\n\r"));
            arq.erase(arq.find_last_not_of(" \t\n\r") + 1);

            // Chamando a versão corrigida (Completo para Multi-Cluster)
            if (insertFile(diskPath, bs, arq, nome)) {
                entries = readRootDirectory(diskPath, bs); 
            }
        }
        else if (opcao == 4) {
            string nome;
            cout << "Nome do arquivo a apagar: ";
            getline(cin, nome);
            
            if (deleteFile(diskPath, bs, nome)) {
                entries = readRootDirectory(diskPath, bs);
            }
        }
        else if (opcao == 5) {
            string antigo, novo;
            cout << "Nome atual do arquivo: ";
            getline(cin, antigo);
            cout << "Novo nome (máx 8.3): ";
            getline(cin, novo);
            
            if (renameFile(diskPath, bs, antigo, novo)) {
                entries = readRootDirectory(diskPath, bs);
            }
        }
        else if (opcao == 6) {
            string nome;
            cout << "Nome do arquivo para ver metadados: ";
            getline(cin, nome);
            
            DirectoryEntry* entry = findEntry(entries, nome);
            if (entry) {
                showAttributes(*entry);
            } else {
                cout << "Arquivo não encontrado.\n";
            }
        }
        
    } while (opcao != 0);
    
    cout << "\nEncerrando o programa. Até logo!\n";
    return 0;
}