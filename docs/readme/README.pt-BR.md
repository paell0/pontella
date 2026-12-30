<div align="center">

<h1>
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="../img/logo-dark.png">
  <img src="../img/logo-light.png" alt="Pontella" width="380">
</picture>
</h1>

<b>Use os monitores, o teclado, o mouse, a câmera e o som de outro computador pela sua própria rede.</b><br>
Windows e Linux, em qualquer combinação. Sem conta, sem nuvem, sem cabos.

[English](../../README.md) · [Español](README.es.md) · [Deutsch](README.de.md) · [Français](README.fr.md) · **Português (Brasil)** · [Русский](README.ru.md) · [日本語](README.ja.md) · [简体中文](README.zh-CN.md) · [繁體中文](README.zh-TW.md)

**[Baixar](https://github.com/paell0/pontella/releases/latest)** · Windows · Ubuntu 24.04 / 26.04 · Arch Linux

<picture>
  <source media="(prefers-reduced-motion: reduce)" srcset="../img/hero-still.webp">
  <source media="(prefers-color-scheme: dark)" srcset="../img/hero-dark.webp">
  <img src="../img/hero-light.webp" alt="Um notebook ligado por uma ponte aos dois monitores de outro computador" width="100%">
</picture>

</div>

*Pontella* significa “ponte pequena” em galego. Você tem uma boa mesa com um PC e um notebook ao lado. Abra o Pontella nos dois e o notebook usa os monitores do PC como se estivessem conectados a ele, com o teclado, o mouse, a webcam, o microfone e os alto-falantes. Pressione as duas teclas <kbd>Ctrl</kbd> e você volta ao PC.

> [!NOTE]
> Esta é uma versão resumida. A documentação completa está em [inglês](../../README.md).

## Recursos

- **Telas extras de verdade.** Os monitores do outro computador passam a ser seus.
- **Teclado e mouse.** Eles acompanham a imagem, e vale o layout do seu próprio teclado.
- **Câmera, microfone e alto-falantes.** Qualquer aplicativo pode usá-los. A câmera e o microfone só ligam enquanto um aplicativo os usa.
- **Uma só área de transferência.** Texto, imagens, arquivos e pastas inteiras: copie de um lado, cole do outro.
- **Privado.** Tudo vai direto de um computador ao outro, criptografado.

## Modos de tela

<table>
<tr>
<th width="33%">Estender</th>
<th width="33%">Duplicada</th>
<th width="33%">Duplicar e estender</th>
</tr>
<tr>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-extend-dark.svg"><img src="../img/mode-extend-light.svg" alt=""></picture></td>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-mirror-dark.svg"><img src="../img/mode-mirror-light.svg" alt=""></picture></td>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-both-dark.svg"><img src="../img/mode-both-light.svg" alt=""></picture></td>
</tr>
<tr>
<td valign="top">Os monitores são telas novas, ao lado das que você já tem.</td>
<td valign="top">Você vê e controla a tela que já existe.</td>
<td valign="top">O monitor principal duplica a tela e os outros a estendem.</td>
</tr>
</table>

## Instalação

Instale a mesma versão nos **dois** computadores. Todos os pacotes estão em [Releases](https://github.com/paell0/pontella/releases/latest).

**Windows**: execute `Pontella-<version>-instalador.exe`. Ele ainda não é assinado, por isso o SmartScreen mostra um aviso.

**Ubuntu**
```bash
sudo apt install ./pontella_*.deb
```

**Arch Linux**
```bash
sudo pacman -U pontella-*.pkg.tar.zst
```

## Primeiros passos

1. **Abra o Pontella nos dois computadores**, na mesma rede. Se o outro não aparecer, digite o endereço IP dele.
2. **Emparelhe.** Confira se as duas telas mostram os mesmos seis dígitos e aceite nas duas.
3. **Conecte.** Escolha quem empresta os monitores e um modo de tela, e aceite no outro computador.
4. **Alterne com as duas teclas <kbd>Ctrl</kbd>.** Pressione <kbd>Ctrl</kbd> esquerda e direita juntas para passar o teclado e o mouse de um computador ao outro.

## Segurança e privacidade

- Criptografia TLS 1.3. Só computadores emparelhados podem se conectar.
- Sem servidores, sem contas, sem telemetria. O Pontella só pergunta ao GitHub se há uma versão nova, e a busca automática pode ser desativada.
- As atualizações são assinadas e só são instaladas quando você quer.

## Bom saber

- O Pontella ainda está em desenvolvimento.
- No Linux é preciso usar Wayland (KDE Plasma 6 ou GNOME). Não funciona em X11 nem no macOS.
- O computador que empresta os monitores precisa estar ligado.
- O microfone no Windows precisa do [VB-CABLE](https://vb-audio.com/Cable/), e a câmera no Linux, do `v4l2loopback`.
- Para jogos rápidos, um switch KVM ainda é a melhor opção.

Software livre sob a [GPL-3.0-or-later](../../LICENSE). Encontrou um erro de tradução? [Avise](https://github.com/paell0/pontella/issues).
