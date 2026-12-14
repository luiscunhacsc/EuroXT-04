# Schneider Euro XT • C Edition 0.4

## Começar no Windows x64

Extrai a pasta completa para uma pasta gravável e abre EuroXT.exe. O arranque usa o monitor CM14, a BIOS Schneider v1.01, o 8088 a 9,54 MHz por predefinição, o Intel 8087 experimental e o HD20 com FreeDOS. Não exige Python, Unicorn ou instalação de dependências adicionais. O código de teclado corresponde à posição física da tecla. A pontuação pode divergir do teclado português.

No prompt C:\>, escreve TEST87 e carrega em Enter. O pequeno programa em Assembly consulta a BIOS, multiplica 6 por 7 e calcula a raiz quadrada de 81. A mensagem «8087 OK» só aparece se a BIOS indicar a presença do coprocessador e os resultados forem 42 e 9. Para comparar, desmarca Maquina → Intel 8087. A máquina reinicia e o mesmo comando deve indicar «8087 absent». Podes ligar novamente a opção no mesmo menu.

Também podes escrever MENU, WORKS, DERIVE, QBASIC e SKY C. Para SKY H, escolhe primeiro Visualizacao → MM12 (Hercules). Mudar de monitor ou de coprocessador reinicia a máquina. Sai dos programas e guarda o trabalho antes de o fazeres.

## Som e diagnóstico

A ROM programa o canal 2 do temporizador 8253 para o apito do POST. O ficheiro POST.wav contém o sinal PCM obtido no teste do emulador, com 9 689 amostras a 44,1 kHz. O divisor 1331 produz uma frequência nominal de cerca de 896 Hz. F10 liga ou desliga a reprodução no Windows. Se não houver dispositivo disponível, o emulador pode continuar em silêncio.

F9 abre o painel lateral. A frequência é calculada a partir dos ciclos estimados e do tempo do computador anfitrião, em janelas de pelo menos meio segundo. Pode oscilar durante o arranque, pausas ou redimensionamento. O painel mostra os registos, a ocupação da fila, IRQ0, a pilha e as palavras de controlo e estado do 8087, a memória convencional indicada pela BIOS e a quantidade de bytes não nulos nos primeiros 640 KiB. Esta última é uma medida do conteúdo da RAM e não permite inferir a memória livre do DOS. Os indicadores na barra inferior assinalam atividade recente em A: e no HD20.

## Trocar disquetes com o DOS em execução

1. No prompt C:\>, seleciona Disquete → Demo 1 - Coimbra.
2. Escreve TYPE A:OLA.TXT. Deves obter «EURO XT - COIMBRA - Drive A OK».
3. Seleciona Disquete → Retirar disquete e depois Demo 2 - Schneider.
4. Repete TYPE A:OLA.TXT. Deves obter «EURO XT - SCHNEIDER - Drive A OK».

O teclado segue o mapa DOS americano. Para escrever os dois pontos num teclado físico português, usa Shift com a tecla imediatamente à direita de L. A opção Inserir imagem aceita imagens RAW de 360 ou 720 KiB em modo de leitura. As duas imagens de demonstração são de 720 KiB. Retira a disquete com a unidade inativa. Uma nova imagem substitui a anterior sem alterar o HD20. A seleção de arranque ou a reinicialização pelo menu repõe as unidades do perfil escolhido.

## Janela e monitor

| Ação | Comando |
| --- | --- |
| Painel técnico | F9 |
| Som do PC Speaker | F10 |
| Alternar entre janela e ecrã inteiro | F11 ou duplo clique na área da janela |
| Entrar no SETUP original | F12 ou SETUP BIOS |
| Mostrar apenas o sinal, o monitor ou o conjunto | Visualizacao |
| Mostrar a caixa à direita do monitor | Visualizacao → Secretaria panoramica |
| Ativar ou desativar curvatura e mistura de píxeis | Visualizacao → Curvatura e fosforo CRT |
| Alternar linhas de varrimento com o filtro CRT ativo | Visualizacao → Linhas de varrimento CRT |
| Suspender e retomar | Maquina → Pausa / continuar |

Em ecrã inteiro, F11 recupera a barra de menus. A vista panorâmica volta à apresentação empilhada quando a largura útil é inferior a 1,48 vezes a altura. Os filtros só afetam a apresentação. Para máxima nitidez em texto pequeno, desliga a curvatura.

## Velocidade e SETUP

O arranque inicial é acelerado. O SETUP inicia com 9,54 MHz e a aplicação passa automaticamente para o ritmo da BIOS ao entrar no DOS. Para retirar o limite usa Maquina → Ritmo maximo. Para voltar a aplicá-lo escolhe Ritmo da BIOS (aprox.). No prompt do DOS, prime F12. Usa as setas até Speed (sete vezes para baixo na configuração testada), Page Up ou Page Down para escolher 4,77, 7,15 ou 9,54 MHz e Enter para aceitar. Esc cancela. A BIOS pode reiniciar a máquina e pedir F1. As alterações da configuração perdem-se ao reiniciar pelo menu ou ao sair.

No modo limitado, o emulador atribui 4 770, 7 150 ou 9 540 ciclos estimados por milissegundo. timing.c usa uma fila de quatro bytes. Guarda instruções já lidas mesmo que a RAM seja alterada e descarta a fila nas transferências de controlo. O custo de execução depende do tipo de instrução, dos acessos de dados e da disponibilidade de bytes na fila. O modelo aproxima a sobreposição de execução e pré-leitura. Não reproduz todas as fases do barramento, os tempos específicos de cada endereço efetivo ou a execução concorrente do 8087. A velocidade máxima usa o interpretador direto, sem fila. O canal 0 do PIT gera IRQ0 conforme o divisor programado. O modelo usa 1 193 182 impulsos por segundo e um acumulador fracionário, com suporte para carregamento e leitura dos contadores e retenção do valor para leitura. O modo limitado sincroniza o PIT com o orçamento de ciclos. O arranque acelerado usa uma proporção fixa e o modo máximo distribui o tempo de cada intervalo pelos passos executados. Os modos 2 e 3 são os principais modos implementados. Os disparos externos, a contagem BCD, o refrescamento físico da DRAM e o som gerado por comutação direta da porta não são integralmente reproduzidos.

## Guardar sem alterar o disco base

As escritas do DOS afetam uma cópia em memória. O asterisco na barra indica alterações ao disco. Guarda os documentos dentro da aplicação, sai para C:\> e usa Maquina → Guardar HD20 em sessao.img. A operação substitui a sessão anterior. Ao sair com alterações, a janela pergunta se as queres guardar. Evita executar duas instâncias na mesma pasta.

O ficheiro biblioteca.img desta versão incorpora TEST87.COM. Para recuperar a sessão da v0.3, copia apenas sessao.img da pasta antiga com o programa fechado e mantém uma cópia de segurança. O ficheiro da v0.2 permanece intacto. Se existir sessao.img, este tem prioridade sobre biblioteca.img. Para usar uma sessão da v0.2, copia-a com o emulador fechado e conserva o original. Essa sessão antiga não terá TEST87. Para regressar à imagem incluída, fecha o emulador e muda o nome de sessao.img. A sessão guarda o disco, sem a RAM ou a configuração do SETUP.

## Diagnósticos e limites

Verificar.cmd executa Testes.exe e BIOS.exe. Usa ficheiros originais da pasta sem gravar a sessão. A linha «OK sector 2 read FAILED» confirma que a corrupção introduzida deliberadamente em memória foi detetada. Arranque → Disquete 720K - BIOS e HD20 de teste - BIOS executam a ROM original. Os modos diretos mantêm os serviços simulados da v0.1 e o teste direto do 8087 é independente da opção da máquina FreeDOS.

- resultados.txt reúne os testes em Linux x86-64 com GCC. Incluem 1 048 576 casos de aritmética lógica e inteira de 8 bits, retenção e descarte de instruções na fila, os três orçamentos de ciclos, renderização CRT, leitura de discos, teclado, SETUP, gravação e releitura após reinício em memória. A diferença de alguns ciclos no fim de cada orçamento deve-se à última instrução. Os testes verificam o cálculo do orçamento, sem aferir o tempo de um 8088 físico.
- A BIOS executa o POST a partir de FFFF:0000. A interface de teclado responde ao sinal de reinicialização na porta 61h com AAh através da IRQ1. Os testes verificam que o arranque passa sem F1 automático. Mantém-se o recurso a F1 se a BIOS o pedir durante o primeiro arranque.
- O 8087 implementa um subconjunto de operações em long double. O modelo é síncrono. Faltam instruções, exceções, estados, precisão e arredondamento rigorosos. Instruções sem implementação podem parar a máquina. Se acontecer, regista o endereço e o opcode na barra e experimenta desativar o 8087.
- apps.txt contém as provas de arranque. Para as aplicações de texto, o primeiro registo é CGA e o segundo Hercules. Para SkyGlobe testa-se SKY C em CGA e SKY H em Hercules. A coluna variation conta os píxeis diferentes do primeiro. Estes testes verificam os ecrãs iniciais ou a presença de saída gráfica. A exatidão dos cálculos astronómicos e as restantes funções das aplicações não foram verificadas.
- Os executáveis foram compilados para Windows x64 com Zig 0.13.0 e inspecionados estaticamente. A janela, o teclado do anfitrião e a reprodução de áudio e a gravação no sistema de ficheiros Windows aguardam validação nesse sistema.

## Código e reprodução

Em Linux, executa bash build.sh para compilar e testar ou bash build.sh windows para gerar igualmente os três executáveis com zig no PATH. Depois usa bash apps.sh para as provas de aplicações. Define EUROXT_PCM=1 ao executar o teste probe para obter POST.raw (mono, 16 bits little-endian, 44 100 Hz). Para reconstruir o programa DOS usa GNU Binutils.

    as --32 TEST87.S -o /tmp/test87.o
    objcopy -O binary -j .text /tmp/test87.o TEST87.COM

cpu.c contém o interpretador. board.c gere PIC, DMA, teclado, RTC e disquete. hd.c trata do HD20. session.c e timing.c coordenam o ritmo e a pré-leitura. pit.c emula os contadores e produz áudio. win_audio.c envia o sinal para o Windows. fpu.c gere o coprocessador. video.c converte a memória gráfica em píxeis. crt.c aplica o filtro. windows.c implementa a interface Win32 e GDI+.

A BIOS, as fotografias, a ROM de caracteres, as imagens e as aplicações provêm do ZIP privado fornecido. Mantém o pacote para uso pessoal. Consulta crt/ORIGEM.txt e fontes/FreeDOS/ORIGEM.txt. A receita Python arquivada em fontes serve apenas como referência.
