<div align="center">

<h1>
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="../img/logo-dark.png">
  <img src="../img/logo-light.png" alt="Pontella" width="380">
</picture>
</h1>

<b>Use os monitores, o teclado, o mouse, a câmera e o som de outro computador pela sua própria rede.</b><br>
Windows, Linux e macOS, em qualquer combinação. Sem conta, sem nuvem, sem cabos.<br>
<a href="https://pontella.app/en/"><b>pontella.app</b></a>

<br>

[English](../../README.md) · [Español](README.es.md) · [Deutsch](README.de.md) · [Français](README.fr.md) · **Português (Brasil)** · [Русский](README.ru.md) · [日本語](README.ja.md) · [简体中文](README.zh-CN.md) · [繁體中文](README.zh-TW.md)

![Windows](https://img.shields.io/badge/Windows-10%20%7C%2011-0078D4?style=flat-square)
![macOS](https://img.shields.io/badge/macOS-14%2B%20%C2%B7%20Apple%20Silicon-333333?style=flat-square&logo=apple)
![Ubuntu](https://img.shields.io/badge/Ubuntu-24.04%20%7C%2026.04-E95420?style=flat-square&logo=ubuntu&logoColor=white)
![Arch Linux](https://img.shields.io/badge/Arch%20Linux-Plasma%206-1793D1?style=flat-square&logo=archlinux&logoColor=white)
![Wayland](https://img.shields.io/badge/Wayland-nativo-FFBC00?style=flat-square&logo=wayland&logoColor=black)<br>
![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?style=flat-square&logo=cplusplus&logoColor=white)
![Qt 6](https://img.shields.io/badge/Qt-6-41CD52?style=flat-square&logo=qt&logoColor=white)
![TLS 1.3](https://img.shields.io/badge/criptografia-TLS%201.3-0F766E?style=flat-square)
![Licença](https://img.shields.io/badge/licen%C3%A7a-GPL--3.0--or--later-2563EB?style=flat-square)
![Status](https://img.shields.io/badge/status-em%20desenvolvimento-F59E0B?style=flat-square)

**[Baixar](https://github.com/paell0/pontella/releases/latest)** · Windows · Ubuntu 24.04 / 26.04 · Arch Linux · macOS

**Pontella para Mac:** [Guia do Mac](../macos.md) · [Compile você mesmo](../building.md#macos)

[Recursos](#recursos) · [Modos de tela](#modos-de-tela) · [Ou um switch KVM?](#pontella-ou-um-switch-kvm) · [Instalação](#instalação) · [Primeiros passos](#primeiros-passos) · [Segurança](#segurança-e-privacidade) · [Perguntas](#perguntas-frequentes) · [Compilar](../building.md)

<picture>
  <source media="(prefers-reduced-motion: reduce)" srcset="../img/hero-still.webp">
  <source media="(prefers-color-scheme: dark)" srcset="../img/hero-dark.webp">
  <img src="../img/hero-light.webp" alt="Um notebook ligado por uma ponte aos dois monitores de outro computador. Uma janela se move ao mesmo tempo no notebook e no primeiro monitor, e depois passa para o segundo" width="100%">
</picture>

</div>

*Pontella* significa “ponte pequena” em galego. Você tem uma boa mesa com um PC e um notebook ao lado. Abra o Pontella nos dois e o notebook usa os monitores do PC como se estivessem conectados a ele, com o teclado, o mouse, a webcam, o microfone e os alto-falantes. Pressione as duas teclas <kbd>Ctrl</kbd> e você volta ao PC.

Funciona nos dois sentidos, e qualquer sistema compatível pode fazer qualquer um dos dois papéis.

> [!NOTE]
> O Pontella está em desenvolvimento ativo. Testado em hardware real: Windows ↔ Windows, Windows ↔ Arch Linux e macOS ↔ macOS. O Ubuntu foi testado principalmente em máquinas virtuais.

## Recursos

- 🖥️ **Telas extras de verdade.** Os monitores do outro computador passam a ser seus, cada um com seu próprio fluxo de vídeo. Ou [duplique as que você já tem](#modos-de-tela).
- ⌨️ **Teclado e mouse.** Eles acompanham a imagem. As teclas são enviadas pela posição física, então vale o layout do seu próprio teclado.
- 🎙️ **Câmera, microfone e alto-falantes.** Os fluxos de câmera e microfone iniciam sob demanda. A tabela abaixo mostra os recursos de cada sistema.
- 📋 **Uma só área de transferência.** Texto, imagens, arquivos e pastas inteiras de qualquer tamanho. Copie de um lado, cole do outro. O que passar de 100 MB espera a sua confirmação, e você pode desativar a área de transferência a qualquer momento.
- 🔒 **Privado por padrão.** Tudo vai direto de um computador ao outro, criptografado. Nada sai da sua rede.
- 🤝 **Emparelhe uma vez.** Confira um código de seis dígitos nas duas telas e pronto.
- ⚡ **Vídeo por hardware quando disponível.** H.264 na placa de vídeo, com alternativa pelo processador.
- 🔁 **Continua de onde parou.** Se a rede cair, o Pontella tenta reconectar por 30 segundos. Ele também lembra o último modo usado com cada computador.

## Modos de tela

Você escolhe um toda vez que se conecta.

<table>
<tr>
<th width="33%">Estender</th>
<th width="33%">Duplicar</th>
<th width="33%">Duplicar e estender</th>
</tr>
<tr>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-extend-dark.svg"><img src="../img/mode-extend-light.svg" alt="Os dois monitores emprestados mostram novas áreas de trabalho"></picture></td>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-mirror-dark.svg"><img src="../img/mode-mirror-light.svg" alt="O monitor mostra o mesmo que o notebook"></picture></td>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-both-dark.svg"><img src="../img/mode-both-light.svg" alt="O primeiro monitor mostra o mesmo que o notebook e o segundo uma nova área de trabalho"></picture></td>
</tr>
<tr>
<td valign="top">Os monitores emprestados são telas novas, ao lado das que o computador já tem.</td>
<td valign="top">Você vê e controla a tela que o computador já tem, como em uma área de trabalho remota.</td>
<td valign="top">O monitor principal duplica a tela e os outros a estendem.</td>
</tr>
</table>

## Capturas de tela

<div align="center">

<picture><source media="(prefers-color-scheme: dark)" srcset="../img/connect-en-dark.png"><img width="100%" src="../img/connect-en-light.png" alt="Escolha da direção e do modo de tela, com uma prévia da mesa"></picture>
<br><sub>Veja como sua mesa vai ficar antes de conectar</sub>
<br><br>

<picture><source media="(prefers-color-scheme: dark)" srcset="../img/session-en-dark.png"><img width="100%" src="../img/session-en-light.png" alt="Uma sessão em andamento, com o aviso de que a câmera e o microfone estão em uso"></picture>
<br><sub>Saiba sempre quando a câmera ou o microfone estão ligados</sub>
<br><br>

</div>

O aplicativo acompanha o tema claro ou escuro do seu sistema e está disponível em inglês, espanhol, português do Brasil, chinês simplificado, chinês tradicional (Taiwan), japonês, alemão, francês e russo. Ele usa o idioma do sistema, e você pode escolher outro em Configurações.

## O que funciona em cada sistema

| | Windows 11 | KDE Plasma 6 | GNOME | macOS |
|---|:---:|:---:|:---:|:---:|
| Emprestar monitores, teclado e mouse | ✅ | ✅ | ✅ | ✅ |
| Usar os de outro computador como novas telas | ✅ | ✅ | ✅ | ✅ |
| Duplicar | ✅ | ✅ | ✅ | ✅ |
| Alto-falantes | ✅ | ✅ | ✅ | ✅ |
| Microfone virtual | ✅ ¹ | ✅ | ✅ | — |
| Câmera virtual | ✅ | ✅ ² | ✅ ² | Somente no visualizador |
| Área de transferência | ✅ | ✅ | ✅ | ✅ |

<sub>¹ **Microfone no Windows:** precisa do [VB-CABLE](https://vb-audio.com/Cable/), um driver gratuito instalado à parte.</sub><br>
<sub>² **Câmera no Linux:** precisa do módulo `v4l2loopback`. No Ubuntu, o pacote `.deb` recomenda esse módulo, então o `apt` normalmente já o instala. No Arch, ele é opcional: instale `v4l2loopback-dkms`.</sub>

Desenvolvido no Arch Linux com Plasma 6, Ubuntu 24.04 e 26.04 com GNOME, e Windows 11. No Linux é preciso usar Wayland. O Windows 10 (1809 ou posterior) deve funcionar, exceto a câmera virtual, mas não foi testado.

## Pontella ou um switch KVM?

| | Switch KVM | Pontella |
|---|:---:|:---:|
| Um único conjunto de monitores, teclado e mouse para os dois computadores | ✅ | ✅ |
| Sem hardware nem cabos extras | ❌ | ✅ |
| Copiar e colar entre computadores | ❌ | ✅ |
| Gratuito e de código aberto | ❌ | ✅ |
| macOS | ✅ | Apple Silicon / Intel (0.4.0+), macOS 14+ |
| Imagem sem compressão, sem atraso adicional | ✅ | ❌ |

Para jogos rápidos, ou para ver a BIOS, um switch KVM ainda é a melhor opção. O Pontella foi feito para trabalhar em uma boa mesa sem comprar um nem mexer em cabos.

## Instalação

Instale o Pontella nos **dois** computadores. Baixe os pacotes para Windows, Ubuntu 24.04 / 26.04, Arch Linux e macOS na [versão mais recente](https://github.com/paell0/pontella/releases/latest), veja [todas as versões](https://github.com/paell0/pontella/releases) ou [compile você mesmo](../building.md#packages). Use a mesma versão nos dois.

**Windows**: execute `Pontella-<version>-Windows-x64-installer.exe`. Ele ainda não é assinado, por isso o SmartScreen mostra um aviso.

**macOS 14 ou posterior, Apple Silicon / Intel (0.4.0+):** baixe o [DMG](https://github.com/paell0/pontella/releases/latest) ou [compile você mesmo](../macos.md#build-and-test). Abra-o, arraste **Pontella** para **Aplicativos**, ejete a imagem e abra o aplicativo. Permita o acesso à rede local e conexões de entrada em uma rede confiável. O aplicativo ainda não é assinado pela Apple, então o macOS bloqueará a primeira abertura: autorize-a em **Ajustes do Sistema → Privacidade e Segurança**.

- Para controlar outro computador a partir do Mac, escolha **Emprestar os meus**. Pressione **Control + Option + Esc** para voltar ao Mac.
- Para controlar o Mac a partir de outro computador, abra **Permissões do Mac**, clique em **Permitir gravação da tela** e **Permitir acessibilidade**, reabra o Pontella e escolha **Duplicar** ou **Estender**.
- O Mac reproduz o som do sistema localmente enquanto o envia ao outro computador. A câmera remota abre em uma janela que você pode capturar no OBS.

**Ubuntu**
```bash
sudo apt install ./pontella_*.deb
```

**Arch Linux**
```bash
sudo pacman -U pontella-*.pkg.tar.zst
```

Para ver o que o seu computador suporta sem se conectar a nada (Linux):

```bash
pontella --check
```

## Primeiros passos

1. **Abra o Pontella nos dois computadores**, na mesma rede. Cada um aparece na lista do outro. Se não aparecer, digite o endereço IP dele.
2. **Emparelhe.** Confira se as duas telas mostram os mesmos seis dígitos e aceite nas duas.
3. **Conecte.** Escolha entre *Usar os monitores dele* e *Emprestar os meus*, selecione um modo de tela e aceite no outro computador.
4. **Alterne com as duas teclas <kbd>Ctrl</kbd>.** Pressione <kbd>Ctrl</kbd> esquerda e direita juntas para passar o teclado e o mouse de um computador ao outro. No Mac, as duas teclas <kbd>Ctrl</kbd> só retornam ao Mac; use **Ir para “…”** para voltar ao outro computador.

## Como funciona

```mermaid
flowchart LR
    subgraph L["Empresta seus monitores"]
        direction TB
        M["Monitores e alto-falantes"]
        K["Teclado e mouse"]
        C["Câmera e microfone"]
    end
    subgraph U["Usa os monitores"]
        direction TB
        D["Telas virtuais ou duplicadas"]
        A["Seus aplicativos"]
    end
    D == "vídeo H.264, som" ==> M
    K -- "entrada" --> A
    C -. "só enquanto em uso" .-> A
    L <-- "área de transferência" --> U
```

Cada fluxo pesado usa sua própria conexão TLS, assim um arquivo grande não trava o mouse. As telas são criadas com KWin e Mutter no Linux, e com o [Virtual Display Driver](https://github.com/VirtualDrivers/Virtual-Display-Driver) no Windows. O Mac usa ScreenCaptureKit para capturar a tela e VideoToolbox para H.264. Os detalhes estão no [protocolo](../protocol.md).

## Segurança e privacidade

- **TLS 1.3 com certificado dos dois lados.** Cada computador gera a própria chave, que nunca sai dele.
- **Emparelhamento resistente a impostores.** Os seis dígitos dependem dos dois certificados. Se alguém entrar no meio, os códigos não batem.
- **Só computadores emparelhados podem se conectar**, e você confirma toda vez, a menos que diga o contrário.
- **Quem está no computador controlado tem prioridade.** Assim que você mexe no mouse ou no teclado dele, o outro não consegue mover nada até passarem 3 segundos. Você também pode desligar o mouse ou o teclado do outro com um clique e continuar usando os monitores.
- **Câmera e microfone ficam desligados** até que um aplicativo os use, e a janela mostra o aviso em vermelho.
- **Nada enorme sai por engano.** Acima de 100 MB ou 1000 arquivos, o envio só acontece quando você clica em “Enviar”, e um clique desativa a área de transferência nos dois sentidos.
- **Senhas ficam fora do histórico da área de transferência** quando o seu gerenciador de senhas as marca como secretas.
- **As atualizações são assinadas.** O Pontella só instala uma versão nova se você clicar em “Atualizar” e a assinatura for válida, venha de onde vier.
- **Sem servidores, sem contas, sem telemetria.** A única consulta que ele faz na internet é para ver se há uma versão nova no GitHub: ao abrir, uma vez por dia, ao encerrar uma sessão e quando você pede. Ele não envia nada sobre você, e a busca automática pode ser desativada no menu Configurações.

No Mac, as atualizações são manuais e o Pontella não verifica se há novas versões.

Os computadores anunciam o nome e o sistema na rede local para se encontrarem. O Pontella usa a porta **47810**, TCP e UDP.

## Perguntas frequentes

<details>
<summary><b>O outro computador não aparece</b></summary>

Os dois precisam estar na mesma rede com o Pontella aberto. No Windows, a rede precisa estar marcada como *privada*: o instalador não abre o firewall em redes públicas. No Linux, o pacote configura o `ufw` se ele estiver ativo; com outro firewall, abra a porta 47810, TCP e UDP. Você também pode emparelhar digitando o endereço IP.
</details>

<details>
<summary><b>Posso usar pela internet?</b></summary>

Ele não foi pensado para isso. O Pontella encontra e conecta computadores na mesma rede e não tem servidores intermediários.
</details>

<details>
<summary><b>Qual é a diferença para uma área de trabalho remota ou um KVM por software?</b></summary>

Uma área de trabalho remota mostra uma tela que já existe. Um KVM por software compartilha o teclado e o mouse, mas não a imagem. O Pontella faz as duas coisas e ainda pode transformar os monitores do outro computador em telas adicionais.
</details>

<details>
<summary><b>O teclado não alcança algumas janelas do Windows</b></summary>

Quando o Windows é o computador controlado, as entradas não chegam a janelas executadas como administrador nem à tela de bloqueio.
</details>

<details>
<summary><b>Funciona no X11 ou no macOS?</b></summary>

No Linux, é necessário usar Wayland. A [versão para macOS](../macos.md) funciona em Apple Silicon / Intel (0.4.0+). Consulte o guia para permissões e configuração.
</details>

## Documentação

| | |
|---|---|
| [Compilação](../building.md) | Compilar, empacotar, testar e se localizar no código |
| [Guia do Mac](../macos.md) | Instalação, permissões, dispositivos e diagnóstico |
| [Protocolo](../protocol.md) | Emparelhamento, sessões, modos e canais |
| [Contribuir](../../CONTRIBUTING.md) | Relatar um problema ou propor uma mudança |
| [Segurança](../../SECURITY.md) | Relatar uma vulnerabilidade em privado |
| [Histórico de mudanças](../../CHANGELOG.md) | O que cada versão traz |

O código, os comentários e as mensagens de commit estão em inglês. As traduções da interface ficam em [`app/i18n/`](../../app/i18n).

## Licença

Copyright © 2026 [paell0](https://github.com/paell0)

O Pontella é software livre sob a [Licença Pública Geral GNU](../../LICENSE), versão 3 ou, se preferir, qualquer versão posterior (`GPL-3.0-or-later`). Você pode usar, alterar e compartilhar; se distribuir, modificado ou não, precisa fornecer o código-fonte sob a mesma licença. Não tem garantia. Os componentes de terceiros no instalador do Windows mantêm [suas próprias licenças](../../app/installers/licenses/THIRD-PARTY.txt).

## Agradecimentos

O pacote para Mac inclui [estes componentes de terceiros e suas licenças](../../app/macos/THIRD-PARTY.txt).

O Pontella é construído com [Qt](https://www.qt.io/), [FFmpeg](https://ffmpeg.org/), [OpenSSL](https://www.openssl.org/), [PipeWire](https://pipewire.org/), [KPipeWire](https://invent.kde.org/plasma/kpipewire), [v4l2loopback](https://github.com/v4l2loopback/v4l2loopback) e [Virtual Display Driver](https://github.com/VirtualDrivers/Virtual-Display-Driver).

Encontrou um erro de tradução? [Avise](https://github.com/paell0/pontella/issues).
