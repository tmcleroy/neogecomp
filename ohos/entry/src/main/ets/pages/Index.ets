// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogeocomp.
import { window } from '@kit.ArkUI';
import { BusinessError } from '@kit.BasicServicesKit';
import { hilog } from '@kit.PerformanceAnalysisKit';
import { picker } from '@kit.CoreFileKit';
import { fileIo as fs } from '@kit.CoreFileKit';
import { NeoGameInfo, NEO_GAMES } from './GameCatalog';

const APP_FOLDER = 'neogeocomp-mslug';

@Entry
@Component
struct Index {
  @State started: boolean = false;
  @State selectedId: string = 'mslug';
  @State selectedName: string = 'Metal Slug';
  @State selectedRomSet: string = 'mslug';
  @State romReady: boolean = false;
  @State status: string = 'Metal Slug is built in; choose a ROM for another game.';
  private games: NeoGameInfo[] = NEO_GAMES;

  aboutToAppear(): void {
    const ctx = this.getUIContext().getHostContext();
    if (!ctx) {
      return;
    }
    window.getLastWindow(ctx).then((win: window.Window) => {
      win.setWindowKeepScreenOn(true).catch((err: BusinessError) => {
        console.error(`keep screen on failed: ${err.code}`);
      });
    }).catch((err: BusinessError) => {
      console.error(`get window failed: ${err.code}`);
    });
  }

  private selectGame(game: NeoGameInfo): void {
    this.selectedId = game.id;
    this.selectedName = game.name;
    this.selectedRomSet = game.romSet;
    this.romReady = game.id === 'mslug';
    this.status = game.id === 'mslug'
      ? 'Metal Slug is built in; you can also choose its ROM.'
      : 'Choose this game\'s ROM archive (.zip).';
  }

  private async pickRom(): Promise<void> {
    const ctx = this.getUIContext().getHostContext();
    if (!ctx) {
      this.status = 'No application context; cannot choose a file.';
      return;
    }
    try {
      const documentPicker = new picker.DocumentViewPicker(ctx);
      const options = new picker.DocumentSelectOptions();
      options.maxSelectNumber = 1;
      options.fileSuffixFilters = ['Game ROM (.zip)|.zip'];
      const uris: string[] = await documentPicker.select(options);
      if (uris.length === 0) {
        return;
      }
      const appFiles = ctx.getApplicationContext().filesDir;
      const romDir = `${appFiles}/${APP_FOLDER}/rom`;
      if (!fs.accessSync(romDir)) {
        fs.mkdirSync(romDir, true);
      }
      const destPath = `${romDir}/${this.selectedRomSet}.zip`;
      const src = fs.openSync(uris[0], fs.OpenMode.READ_ONLY);
      try {
        const dst = fs.openSync(destPath, fs.OpenMode.CREATE | fs.OpenMode.WRITE_ONLY | fs.OpenMode.TRUNC);
        try {
          fs.copyFileSync(src.fd, dst.fd);
        } finally {
          fs.closeSync(dst);
        }
      } finally {
        fs.closeSync(src);
      }
      this.romReady = true;
      this.status = `ROM copied: ${this.selectedName} (${this.selectedRomSet}.zip)`;
    } catch (err) {
      this.status = `Choosing the ROM failed: ${String(err)}`;
    }
  }

  private startGame(): void {
    if (this.selectedId !== 'mslug' && !this.romReady) {
      this.status = 'Choose this game\'s ROM first.';
      return;
    }
    const ctx = this.getUIContext().getHostContext();
    if (!ctx) {
      this.status = 'No application context; cannot start.';
      return;
    }
    try {
      const appFiles = ctx.getApplicationContext().filesDir;
      const root = `${appFiles}/${APP_FOLDER}`;
      const romDir = `${root}/rom`;
      if (!fs.accessSync(romDir)) {
        fs.mkdirSync(romDir, true);
      }
      const launchPath = `${root}/launch.txt`;
      const launchMode = fs.accessSync(launchPath)
        ? fs.OpenMode.WRITE_ONLY | fs.OpenMode.TRUNC
        : fs.OpenMode.CREATE | fs.OpenMode.WRITE_ONLY;
      hilog.info(0x0000, 'NeoLauncher', 'root=%{public}s launch=%{public}s', root, launchPath);
      const launch = fs.openSync(launchPath, launchMode);
      fs.writeSync(launch.fd, `id=${this.selectedId}\nrom=${this.selectedRomSet}.zip\n`);
      fs.closeSync(launch);
      const stat = fs.statSync(launchPath);
      hilog.info(0x0000, 'NeoLauncher', 'wrote %{public}s (%{public}d bytes)', launchPath, stat.size);
      this.started = true;
    } catch (err) {
      this.status = `Could not write the launch file: ${String(err)}`;
    }
  }

  @Builder
  launcher() {
    Row() {
      Column({ space: 10 }) {
        Text('NEOGEOCOMP')
          .fontSize(30)
          .fontWeight(FontWeight.Bold)
          .fontColor(Color.White)
        Text('Choose a game, then its ROM')
          .fontSize(13)
          .fontColor('#8b949e')
        List({ space: 4 }) {
          ForEach(this.games, (game: NeoGameInfo) => {
            ListItem() {
              Row() {
                Text(game.name)
                  .fontSize(13)
                  .fontColor(this.selectedId === game.id ? Color.White : '#c9d1d9')
                  .layoutWeight(1)
                  .maxLines(1)
                  .textOverflow({ overflow: TextOverflow.Ellipsis })
                Text(game.id)
                  .fontSize(10)
                  .fontColor(this.selectedId === game.id ? '#dbeafe' : '#8b949e')
                  .margin({ left: 6 })
              }
              .width('100%')
              .padding(8)
              .backgroundColor(this.selectedId === game.id ? '#1f6feb' : '#161b22')
              .borderRadius(6)
            }
            .onClick(() => {
              this.selectGame(game);
            })
          }, (game: NeoGameInfo) => game.id)
        }
        .layoutWeight(1)
        .width('100%')
        .scrollBar(BarState.Auto)
      }
      .width('44%')
      .height('100%')
      .padding(16)

      Column({ space: 14 }) {
        Text(this.selectedName)
          .fontSize(22)
          .fontWeight(FontWeight.Medium)
          .fontColor(Color.White)
          .maxLines(2)
          .textOverflow({ overflow: TextOverflow.Ellipsis })
        Text(`ROM set: ${this.selectedRomSet}`)
          .fontSize(12)
          .fontColor('#8b949e')
        Button('Choose ROM (.zip)')
          .width('100%')
          .onClick(() => {
            this.pickRom();
          })
        Text(this.romReady ? 'ROM ready' : (this.selectedId === 'mslug' ? 'Built-in mslug is available' : 'ROM not chosen'))
          .fontSize(13)
          .fontColor(this.romReady || this.selectedId === 'mslug' ? '#3fb950' : '#d29922')
        Button('Start game')
          .width('100%')
          .enabled(this.romReady || this.selectedId === 'mslug')
          .onClick(() => {
            this.startGame();
          })
        Text(this.status)
          .fontSize(12)
          .fontColor('#8b949e')
          .maxLines(4)
          .textOverflow({ overflow: TextOverflow.Ellipsis })
      }
      .width('56%')
      .height('100%')
      .padding(16)
      .justifyContent(FlexAlign.Center)
    }
    .width('100%')
    .height('100%')
    .padding(12)
    .backgroundColor('#0d1117')
  }

  build() {
    Stack() {
      if (this.started) {
        XComponent({ id: 'SDL_XComponent', type: XComponentType.SURFACE, libraryname: 'SDL3' })
          .id('SDL_XComponent')
          .width('100%')
          .height('100%')
      } else {
        this.launcher()
      }
    }
    .width('100%')
    .height('100%')
  }
}
