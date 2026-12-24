import { deviceInfo } from '@kit.BasicServicesKit';
import { display, LengthMetrics, window } from '@kit.ArkUI';
import { hilog } from '@kit.PerformanceAnalysisKit';
import launcher from 'liblauncher.so';
import { common } from '@kit.AbilityKit';
import { importFolder, installedPlayers, loadLibrary, verifySource } from './Library';
import { runPlan, sessionResult } from './Runtime';
import { createRuntimePlan, describePlan, Game, Player, RuntimeAction, RuntimePlan } from './RuntimePlan';
import { GameInput } from './GameInput';

class GameSurface extends XComponentController {
  private started: boolean = false;
  width: number = 1;
  height: number = 1;
  ready: (id: string, rect: SurfaceRect) => void = () => {};

  onSurfaceChanged(id: string, rect: SurfaceRect): void {
    if (rect.surfaceWidth < 1 || rect.surfaceHeight < 1) return;
    this.width = rect.surfaceWidth;
    this.height = rect.surfaceHeight;
    if (this.started) return;
    this.started = true;
    this.ready(id, rect);
  }

  onSurfaceDestroyed(id: string): void {
    this.started = false;
  }
}

@Entry
@Component
struct Index {
  private context: common.UIAbilityContext = this.getUIContext().getHostContext() as common.UIAbilityContext;
  private players: Player[] = [];
  @State private plans: RuntimePlan[] = [];
  @State private scanning: boolean = false;
  @State private testing: boolean = false;
  @State private testedId: string = '';
  @State private result: string = '';
  @State private message: string = '';
  @State private connected: boolean = false;
  @State private machine: string = '—';
  @State private pageSize: string = '—';
  @State private lastCheck: string = '';
  @State private gameTitle: string = '';
  @State private fullscreen: boolean = false;
  private previousWindow: window.WindowStatusType = window.WindowStatusType.UNDEFINED;
  private playerWindow?: window.Window;
  private preferredHz: number = 0;
  private bufferWidth: number = 0;
  private bufferHeight: number = 0;
  private surface: GameSurface = new GameSurface();
  private input: GameInput = new GameInput();
  private session: string = '';
  private poll: number = -1;

  aboutToAppear(): void {
    this.surface.ready = (id: string, rect: SurfaceRect) => this.startWindow(id, rect);
    this.checkNative();
    this.players = installedPlayers(this.context);
    this.updateLibrary(loadLibrary(this.context.filesDir));
  }

  private updateLibrary(games: Game[]): void {
    this.plans = games.map((game: Game) => createRuntimePlan(game, this.players));
  }

  private async selectFolder(): Promise<void> {
    this.scanning = true;
    this.message = '';
    try {
      const result = await importFolder(this.context, this.plans.map((plan: RuntimePlan) => plan.game));
      this.updateLibrary(result.games);
      this.message = result.errors.join('\n');
      hilog.info(0, 'Launcher', 'Library count %{public}d', this.plans.length);
    } catch (e) {
      this.message = '读取失败 · ' + (e as Error).message;
      hilog.error(0, 'Launcher', 'Import failed %{public}s', JSON.stringify(e));
    } finally {
      this.scanning = false;
    }
  }

  private async testGame(game: Game, mode: RuntimeAction, fullscreen: boolean = false): Promise<void> {
    this.testedId = game.id;
    this.testing = true;
    this.result = mode === 'steam' ? '正在核对 Steam 安装。首次使用请选择 HMDeck 的 steamapps 目录，仅需读取权限。' :
      mode === 'wine' || mode === 'assets' || mode === 'native' || mode === 'offline' ?
        '正在检查或复制游戏文件，首次准备可能需要几分钟…' : '正在独立进程中检查…';
    try {
      const current = await verifySource(game);
      const plan = createRuntimePlan(current, this.players, mode);
      if (game.hasAddressables !== current.hasAddressables || game.hasAssetBundles !== current.hasAssetBundles) {
        this.updateLibrary(this.plans.map((item: RuntimePlan) => item.game.id === game.id ? current : item.game));
      }
      const outcome = await runPlan(plan, this.context, (line: string) => { this.result = line; });
      this.result = mode === 'player' && current.backend === 'il2cpp' ?
        outcome.message + ' · 仅检查引擎，未启动游戏' : outcome.message;
      if (outcome.session) {
        this.session = outcome.session;
        if (fullscreen) {
          const win = await window.getLastWindow(this.context);
          // The first surface can still have its old size during maximize().
          const screen = display.getDisplayByIdSync(win.getWindowProperties().displayId);
          this.bufferWidth = Math.round(screen.width / 2);
          this.bufferHeight = Math.round(screen.height / 2);
          this.previousWindow = win.getWindowStatus();
          await win.maximize(window.MaximizePresentation.ENTER_IMMERSIVE);
          this.playerWindow = win;
          const modes = screen.supportedRefreshRates ?? [];
          this.preferredHz = modes.length ? modes[modes.length - 1] : screen.refreshRate;
        }
        this.fullscreen = fullscreen;
        this.gameTitle = current.title + (mode === 'offline' ? '（离线）' : '');
      }
    } catch (error) {
      const prefix = mode === 'steam' ? 'Steam 启动失败' : mode === 'wine' ? '对照启动失败' : '运行检查失败';
      this.result = prefix + ' · ' + (error as Error).message;
      hilog.error(0, 'Launcher', 'Session error %{public}s', JSON.stringify(error));
    } finally {
      this.testing = false;
    }
  }

  private async openSteamLibrary(game: Game): Promise<void> {
    this.testedId = game.id;
    this.result = '请在 HMDeck 游戏库选择「' + game.title + '」，点击「开始游戏」。使用 Steam 安装的版本和存档。';
    try {
      await this.context.startAbility({ bundleName: 'com.hmdeck.app', abilityName: 'EntryAbility' });
    } catch (e) {
      this.result = '不能打开 HMDeck，请检查是否已安装。' + (e as Error).message;
    }
  }

  private checkNative(): void {
    try {
      const info = launcher.getSystemInfo();
      this.machine = info.machine;
      this.pageSize = info.pageSize.toString() + ' 字节';
      this.connected = true;
    } catch (error) {
      this.machine = '—';
      this.pageSize = '—';
      this.connected = false;
      hilog.error(0, 'Launcher', 'Native system check failed: %{public}s', (error as Error).message);
    }
    this.lastCheck = new Date().toLocaleTimeString();
  }

  @Builder
  infoRow(label: string, value: string) {
    Row({ space: 16 }) {
      Text(label)
        .fontSize(15)
        .fontColor('#A8BDD2')
      Text(value)
        .fontSize(16)
        .fontWeight(FontWeight.Medium)
        .fontColor('#EDF5FF')
        .textAlign(TextAlign.End)
        .layoutWeight(1)
    }
    .width('100%')
    .padding({ top: 12, bottom: 12 })
  }

  private focusGame(): void {
    try {
      this.getUIContext().getFocusController().requestFocus('gameInput');
    } catch (e) {
      hilog.warn(0, 'Launcher', 'Game focus: %{public}s', (e as Error).message);
    }
  }

  private async returnToLibrary(): Promise<void> {
    this.gameTitle = '';
    this.input.release();
    const win = this.playerWindow;
    if (!win) return;
    this.playerWindow = undefined;
    this.fullscreen = false;
    try {
      if (this.previousWindow === window.WindowStatusType.FLOATING) {
        await win.recover();
      } else if (this.previousWindow === window.WindowStatusType.MAXIMIZE) {
        await win.maximize(window.MaximizePresentation.EXIT_IMMERSIVE);
      }
    } catch (error) {
      hilog.warn(0, 'Launcher', 'Restore window: %{public}s', (error as Error).message);
    }
  }

  private startWindow(id: string, rect: SurfaceRect): void {
    if (!this.fullscreen) {
      this.bufferWidth = Math.round(rect.surfaceWidth);
      this.bufferHeight = Math.round(rect.surfaceHeight);
    }
    const rc = launcher.openWindow(id, this.session + '\n' + this.bufferWidth + '\n' + this.bufferHeight +
      '\n' + (this.fullscreen ? this.preferredHz : 0));
    if (rc !== 0) {
      this.result = '游戏窗口创建失败 · ' + rc;
      this.returnToLibrary();
      return;
    }
    this.focusGame();
    this.poll = setInterval(() => {
      const state = launcher.windowState();
      if (state !== 1) {
        clearInterval(this.poll);
        this.returnToLibrary();
        this.result = state < 0 ? '无法将窗口交给游戏进程' : sessionResult(this.session);
      }
    }, 400);
  }

  aboutToDisappear(): void {
    clearInterval(this.poll);
    if (this.gameTitle) {
      launcher.closeWindow();
    }
  }

  @Builder
  playerBar() {
    Row({ space: 8 }) {
      Text(this.fullscreen ? 'ARM64' : this.gameTitle + '  ·  ARM64')
        .fontSize(this.fullscreen ? 13 : 17).fontColor('#EDF5FF')
        .id('gameInput').focusable(true).defaultFocus(true)
        .onBlur(() => this.input.release())
      if (!this.fullscreen) {
        Blank()
      }
      Button('退出游戏').focusable(false).onClick(() => { launcher.closeWindow(); })
        .fontSize(this.fullscreen ? 14 : 16).opacity(this.fullscreen ? 0.65 : 1)
    }.width(this.fullscreen ? 'auto' : '100%').padding(10)
  }

  build() {
    if (this.gameTitle.length > 0) {
      Column() {
        if (!this.fullscreen) {
          this.playerBar()
        }
        Stack({ alignContent: Alignment.TopEnd }) {
          Stack() {
            XComponent({ id: 'game', type: XComponentType.SURFACE, controller: this.surface })
              .width('100%').height('100%')
          }
          .width('100%').height('100%')
          .onMouse((event: MouseEvent) => {
            if (event.action === MouseAction.Press) this.focusGame();
            const density = this.getUIContext().vp2px(1);
            this.input.mouse(event, density * this.bufferWidth / this.surface.width,
              density * this.bufferHeight / this.surface.height);
          })
          if (this.fullscreen) {
            this.playerBar()
          }
        }.width('100%').layoutWeight(1)
      }.width('100%').height('100%').backgroundColor('#101D2C')
      .onKeyPreIme((event: KeyEvent) => this.input.key(event))
      .onKeyEvent((event: KeyEvent) => this.input.key(event))
    } else {
      this.library()
    }
  }

  @Builder
  library() {
    Scroll() {
      Column({ space: 24 }) {
        Row({ space: 14 }) {
          Image($r('app.media.app_icon'))
            .width(54)
            .height(54)
          Column({ space: 4 }) {
            Text($r('app.string.app_name'))
              .fontSize(25)
              .fontWeight(FontWeight.Bold)
              .fontColor('#F3F8FF')
            Text('HarmonyOS PC')
              .fontSize(14)
              .fontColor('#A8BDD2')
          }
          .alignItems(HorizontalAlign.Start)
          .layoutWeight(1)
        }
        .width('100%')

        Row({ space: 12 }) {
          Text('游戏库  ' + this.plans.length)
            .fontSize(21).fontWeight(FontWeight.Bold).fontColor('#EDF5FF').layoutWeight(1)
          Button(this.scanning ? '正在读取…' : '选择游戏目录')
            .id('import-folder')
            .enabled(!this.scanning && !this.testing)
            .backgroundColor('#50E3C2').fontColor('#0C1521')
            .onClick(() => this.selectFolder())
        }.width('100%')
        if (this.message.length > 0) {
          Text(this.message).width('100%').fontColor('#FFAB8E').fontSize(15)
        } else if (this.plans.length === 0) {
          Text('选择 Windows 版游戏文件夹，或包含多个游戏的上级目录。仅检查文件，不修改原件。')
            .width('100%').lineHeight(24).fontColor('#A8BDD2')
        }
        ForEach(this.plans, (plan: RuntimePlan) => {
          Column({ space: 10 }) {
            Text(plan.game.title).fontWeight(FontWeight.Bold).fontSize(21).fontColor('#F3F8FF')
            Text('Unity ' + plan.game.unity + '  ·  ' + plan.game.backend + '  ·  ' + plan.game.platform + ' ' + plan.game.arch)
              .fontColor('#50E3C2').fontSize(16)
            Text(plan.game.exe + '  ·  ' + plan.game.managed + ' 个程序集  ·  ' + plan.game.plugins.length + ' 个原生插件')
              .fontColor('#C1CFDD').fontSize(14)
            Text('构建标识  ' + (plan.game.build || plan.game.id.substring(0, 16)))
              .fontSize(13).fontColor('#A8BDD2')
            Text(describePlan(plan)).fontSize(14).fontColor('#A8BDD2').lineHeight(21)
            Flex({ wrap: FlexWrap.Wrap, space: { main: LengthMetrics.vp(10), cross: LengthMetrics.vp(8) } }) {
              if (plan.actions.includes('native')) {
                Button('原生启动')
                  .enabled(!this.testing && !this.scanning)
                  .fontSize(15).backgroundColor('#50E3C2').fontColor('#0C1521')
                  .onClick(() => this.testGame(plan.game, 'native'))
                Button('全屏启动 · 50%')
                  .enabled(!this.testing && !this.scanning)
                  .fontSize(15).backgroundColor('#26455E').fontColor('#E7F8FF')
                  .onClick(() => this.testGame(plan.game, 'native', true))
              }
              if (plan.actions.includes('offline')) {
                Button('原生离线启动')
                  .enabled(!this.testing && !this.scanning)
                  .fontSize(15).backgroundColor('#26455E').fontColor('#E7F8FF')
                  .onClick(() => this.testGame(plan.game, 'offline'))
              }
              if (plan.actions.includes('steam')) {
                Button('Steam 启动')
                  .id('launch-steam-' + plan.game.id)
                  .enabled(!this.testing && !this.scanning)
                  .fontSize(15).backgroundColor('#26455E').fontColor('#E7F8FF')
                  .onClick(() => this.testGame(plan.game, 'steam'))
                Button('打开 HMDeck')
                  .id('steam-' + plan.game.id)
                  .enabled(!this.testing && !this.scanning)
                  .fontSize(15).backgroundColor('#26455E').fontColor('#E7F8FF')
                  .onClick(() => this.openSteamLibrary(plan.game))
              }
              if (plan.actions.includes('mono')) {
                Button('检查 Mono')
                  .enabled(!this.testing && !this.scanning)
                  .fontSize(15).backgroundColor('#26455E').fontColor('#E7F8FF')
                  .onClick(() => this.testGame(plan.game, 'mono'))
              }
              if (plan.actions.includes('bridge')) {
                Button('检查 Unity 接口')
                  .enabled(!this.testing && !this.scanning)
                  .fontSize(15).backgroundColor('#26455E').fontColor('#E7F8FF')
                  .onClick(() => this.testGame(plan.game, 'bridge'))
              }
              if (plan.actions.includes('player')) {
                Button('加载播放器')
                  .enabled(!this.testing && !this.scanning)
                  .fontSize(15).backgroundColor('#26455E').fontColor('#E7F8FF')
                  .onClick(() => this.testGame(plan.game, 'player'))
              }
              if (plan.actions.includes('assets')) {
                Button('准备游戏资源')
                  .enabled(!this.testing && !this.scanning)
                  .fontSize(15).backgroundColor('#50E3C2').fontColor('#0C1521')
                  .onClick(() => this.testGame(plan.game, 'assets'))
              }
              if (plan.actions.includes('wine')) {
                Button('WineHua 对照运行')
                  .enabled(!this.testing && !this.scanning)
                  .fontSize(15).backgroundColor('#50E3C2').fontColor('#0C1521')
                  .onClick(() => this.testGame(plan.game, 'wine'))
              }
            }
            if (plan.actions.includes('offline')) {
              Text('原生离线启动会告知游戏 Steam 不可用。仅使用本地存档，无云同步和成就。')
                .fontSize(13).fontColor('#A8BDD2')
            }
            Text('全屏启动时，原生渲染宽高各减半。转换和 WineHua 副本需要额外存储空间。')
              .fontSize(13).fontColor('#A8BDD2')
            if (this.testedId === plan.game.id) {
              Text(this.result).fontSize(14).lineHeight(21)
                .fontColor(this.result.startsWith('通过') ? '#50E3C2' : '#FFCC9B')
            }
          }
          .alignItems(HorizontalAlign.Start)
          .width('100%').padding(22).borderRadius(18).backgroundColor('#132336')
        }, (item: RuntimePlan) => JSON.stringify([item.game.id, item.game.data, item.game.exe, item.game.sourceUri,
          item.game.hasAddressables, item.game.hasAssetBundles]))

        Column() {
          Row({ space: 10 }) {
            Circle()
              .width(10)
              .height(10)
              .fill(this.connected ? '#50E3C2' : '#FFAB8E')
            Text(this.connected ? '原生调用成功' : '原生调用失败')
              .fontSize(20)
              .fontWeight(FontWeight.Bold)
              .fontColor(this.connected ? '#50E3C2' : '#FFAB8E')
          }
          .width('100%')
          .margin({ bottom: 16 })

          this.infoRow('设备型号', deviceInfo.productModel)
          this.infoRow('系统版本', deviceInfo.osFullName)
          this.infoRow('系统 API', deviceInfo.sdkApiVersion.toString())
          Divider().color('#2A4057').margin({ top: 6, bottom: 6 })
          this.infoRow('处理器架构', this.machine)
          this.infoRow('内存页大小', this.pageSize)

          Row({ space: 12 }) {
            Text('检查时间 ' + this.lastCheck)
              .fontSize(13)
              .fontColor('#A8BDD2')
              .layoutWeight(1)
            Button('重新检查')
              .height(40)
              .fontSize(15)
              .fontWeight(FontWeight.Medium)
              .fontColor('#0C1521')
              .backgroundColor('#50E3C2')
              .onClick(() => this.checkNative())
          }
          .width('100%')
          .margin({ top: 20 })
        }
        .width('100%')
        .padding(24)
        .borderRadius(22)
        .backgroundColor('#132336')

        Text('原生启动使用 ARM64 和独立存档。退出前请先在游戏内保存。HMDeck 与 WineHua 使用各自的运行环境。')
          .fontSize(14)
          .lineHeight(22)
          .fontColor('#A8BDD2')
          .width('100%')
      }
      .width('100%')
      .constraintSize({ maxWidth: 800 })
      .padding({ left: 24, right: 24, top: 32, bottom: 32 })
    }
    .width('100%')
    .height('100%')
    .backgroundColor($r('app.color.window_background'))
  }
}
