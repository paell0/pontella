<div align="center">

<h1>
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="../img/logo-dark.png">
  <img src="../img/logo-light.png" alt="Pontella" width="380">
</picture>
</h1>

<b>Используйте мониторы, клавиатуру, мышь, камеру и звук другого компьютера по своей сети.</b><br>
Windows и Linux в любом сочетании. Без учётной записи, без облака, без кабелей.

[English](../../README.md) · [Español](README.es.md) · [Deutsch](README.de.md) · [Français](README.fr.md) · [Português (Brasil)](README.pt-BR.md) · **Русский** · [日本語](README.ja.md) · [简体中文](README.zh-CN.md) · [繁體中文](README.zh-TW.md)

**[Скачать](https://github.com/paell0/pontella/releases/latest)** · Windows · Ubuntu 24.04 / 26.04 · Arch Linux

<picture>
  <source media="(prefers-reduced-motion: reduce)" srcset="../img/hero-still.webp">
  <source media="(prefers-color-scheme: dark)" srcset="../img/hero-dark.webp">
  <img src="../img/hero-light.webp" alt="Ноутбук, соединённый мостом с двумя мониторами другого компьютера" width="100%">
</picture>

</div>

*Pontella* по-галисийски — «мостик». У вас удобный стол с ПК, а рядом ноутбук. Откройте Pontella на обоих, и ноутбук будет использовать мониторы ПК так, будто они подключены к нему, а вместе с ними клавиатуру, мышь, веб-камеру, микрофон и динамики. Нажмите обе клавиши <kbd>Ctrl</kbd>, и вы снова за ПК.

> [!NOTE]
> Это краткая версия. Полная документация доступна на [английском](../../README.md).

## Возможности

- **Настоящие дополнительные экраны.** Мониторы другого компьютера становятся вашими.
- **Клавиатура и мышь.** Они переключаются вместе с изображением, и действует ваша раскладка.
- **Камера, микрофон и динамики.** Доступны любому приложению. Камера и микрофон включаются, только пока их использует приложение.
- **Общий буфер обмена.** Текст, изображения, файлы и целые папки: скопируйте на одном компьютере, вставьте на другом.
- **Конфиденциально.** Всё передаётся напрямую между компьютерами в зашифрованном виде.

## Режимы экрана

<table>
<tr>
<th width="33%">Расширить</th>
<th width="33%">Повтор</th>
<th width="33%">Дублировать и расширить</th>
</tr>
<tr>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-extend-dark.svg"><img src="../img/mode-extend-light.svg" alt=""></picture></td>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-mirror-dark.svg"><img src="../img/mode-mirror-light.svg" alt=""></picture></td>
<td align="center"><picture><source media="(prefers-color-scheme: dark)" srcset="../img/mode-both-dark.svg"><img src="../img/mode-both-light.svg" alt=""></picture></td>
</tr>
<tr>
<td valign="top">Мониторы становятся новыми экранами рядом с уже имеющимися.</td>
<td valign="top">Вы видите имеющийся экран и управляете им.</td>
<td valign="top">Основной монитор повторяет экран, остальные его расширяют.</td>
</tr>
</table>

## Установка

Установите одну и ту же версию на **оба** компьютера. Все пакеты — на странице [выпусков](https://github.com/paell0/pontella/releases/latest).

**Windows**: запустите `Pontella-<version>-instalador.exe`. Установщик пока не подписан, поэтому SmartScreen покажет предупреждение.

**Ubuntu**
```bash
sudo apt install ./pontella_*.deb
```

**Arch Linux**
```bash
sudo pacman -U pontella-*.pkg.tar.zst
```

## Начало работы

1. **Откройте Pontella на обоих компьютерах** в одной сети. Если другой компьютер не появился, введите его IP-адрес.
2. **Свяжите их.** Убедитесь, что на обоих экранах одинаковые шесть цифр, и примите запрос на обоих.
3. **Подключитесь.** Выберите, чьи мониторы использовать, и режим экрана, затем примите запрос на другом компьютере.
4. **Переключайтесь двумя клавишами <kbd>Ctrl</kbd>.** Нажмите левую и правую <kbd>Ctrl</kbd> одновременно, чтобы перевести клавиатуру и мышь на другой компьютер.

## Безопасность и конфиденциальность

- Шифрование TLS 1.3. Подключаться могут только связанные компьютеры.
- Без серверов, учётных записей и телеметрии. Pontella лишь проверяет на GitHub, есть ли новая версия, и автоматическую проверку можно отключить.
- Обновления подписаны и устанавливаются только по вашему желанию.

## Полезно знать

- Pontella ещё в разработке.
- В Linux нужен Wayland (KDE Plasma 6 или GNOME). X11 и macOS не поддерживаются.
- Компьютер, который предоставляет мониторы, должен быть включён.
- Для микрофона в Windows нужен [VB-CABLE](https://vb-audio.com/Cable/), для камеры в Linux — `v4l2loopback`.
- Для динамичных игр лучше подойдёт KVM-переключатель.

Свободное ПО под лицензией [GPL-3.0-or-later](../../LICENSE). Нашли ошибку в переводе? [Сообщите нам](https://github.com/paell0/pontella/issues).
