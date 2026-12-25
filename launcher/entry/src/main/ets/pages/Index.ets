import { deviceInfo } from '@kit.BasicServicesKit';
import { display, LengthMetrics, window } from '@kit.ArkUI';
import { hilog } from '@kit.PerformanceAnalysisKit';
import launcher, { GameWindowState } from 'liblauncher.so';
import { columns, LiveMetrics, RecentFrames, RecordHeader, reportLine, rowsOf } from './Performance';
import { PerformanceHistory, PerformanceOverlay, PerformanceRecord } from './PerformanceRecords';
import { common } from '@kit.AbilityKit';
import { fileIo as fs } from '@kit.CoreFileKit';
import { importFolder, installedPlayers, loadLibrary, verifySource } from './Library';
import { runPlan, sessionResult } from './Runtime';
import { createRuntimePlan, describePlan, Game, launchesGame, Player, RuntimeAction, RuntimePlan } from './RuntimePlan';
import { SteamConnection } from './SteamSession';
import { GameInput } from './GameInput';
import { preferences } from '@kit.ArkData';
import { customSize, dimensions, DisplayChoice, displayChoices, displayPlan, Pixels, requestedHz } from './DisplayPlan';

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
  private screenId: number = 0;
  private readonly settings: preferences.Preferences = preferences.getPreferencesSync(this.context, { name: 'display' });
  @State private choices: DisplayChoice[] = displayChoices(display.getDefaultDisplaySync());
  @State private resolution: string = 'auto';
  @State private customWidth: string = '1920';
  @State private customHeight: string = '1080';
  @State private launchFull: boolean = false;
  @State private keepAspect: boolean = true;
  @State private actual: string = '';
  private changingWindow: boolean = false;
  private surface: GameSurface = new GameSurface();
  private input: GameInput = new GameInput();
  private session: string = '';
  private steam?: SteamConnection;
  private readOnlySteam: boolean = false;
  private poll: number = -1;
  @State private panel: boolean = false;
  @State private showHistory: boolean = false;
  @State private recording: boolean = false;
  @State private finalizing: boolean = false;
  @State private seconds: number = 0;
  @State private notice: string = '';
  @State private live?: LiveMetrics = undefined;
  private recent: RecentFrames = new RecentFrames();
  private record?: PerformanceRecord;
  private foreground: boolean = true;
  private buildId: string = '';
  private clearNotice: number = -1;

  aboutToAppear(): void {
    this.surface.ready = (id: string, rect: SurfaceRect) => this.startWindow(id, rect);
    this.loadDisplay();
    window.getLastWindow(this.context).then((win: window.Window) => { this.refreshChoices(win); })
      .catch((e: Error) => { hilog.warn(0, 'Launcher', 'Display: %{public}s', e.message); });
    this.checkNative();
    this.players = installedPlayers(this.context);
    this.updateLibrary(loadLibrary(this.context.filesDir));
  }

  private refreshChoices(win: window.Window): display.Display {
    const screen = display.getDisplayByIdSync(win.getWindowProperties().displayId);
    this.choices = displayChoices(screen);
    if (this.choiceIndex() < 0) this.resolution = 'auto';
    return screen;
  }

  private choiceIndex(): number {
    return this.choices.findIndex((c: DisplayChoice) => c.key === this.resolution);
  }

  private loadDisplay(): void {
    try {
      this.resolution = this.settings.getSync('resolution', 'auto') as string;
      this.customWidth = this.settings.getSync('width', '1920') as string;
      this.customHeight = this.settings.getSync('height', '1080') as string;
      this.launchFull = this.settings.getSync('fullscreen', false) as boolean;
      this.keepAspect = this.settings.getSync('fit', true) as boolean;
    } catch (e) {
      this.message = '无法读取显示设置 · ' + (e as Error).message;
    }
  }

  private async saveDisplay(): Promise<void> {
    try {
      this.settings.putSync('resolution', this.resolution);
      this.settings.putSync('fullscreen', this.launchFull);
      this.settings.putSync('fit', this.keepAspect);
      if (customSize(this.customWidth, this.customHeight)) {
        this.settings.putSync('width', this.customWidth);
        this.settings.putSync('height', this.customHeight);
      }
      await this.settings.flush();
    } catch (e) {
      this.message = '无法保存显示设置 · ' + (e as Error).message;
    }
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

  private async testGame(game: Game, mode: RuntimeAction): Promise<void> {
    const fullscreen = this.launchFull;
    if (this.resolution === 'custom' && !customSize(this.customWidth, this.customHeight) &&
      launchesGame(mode)) {
      this.testedId = game.id;
      this.result = '请在游戏库顶部填写有效的自定义分辨率。';
      return;
    }
    this.testedId = game.id;
    this.testing = true;
    this.result = mode === 'assets' || launchesGame(mode) ?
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
        this.steam = outcome.steam;
        this.readOnlySteam = mode === 'nativeSteam';
        this.session = outcome.session;
        this.showHistory = false;
        this.notice = '';
        this.buildId = current.id;
        const win = await window.getLastWindow(this.context);
        const screen = this.refreshChoices(win);
        this.previousWindow = win.getWindowStatus();
        this.playerWindow = win;
        this.screenId = screen.id;
        if (fullscreen) await win.maximize(window.MaximizePresentation.ENTER_IMMERSIVE);
        this.fullscreen = fullscreen;
        this.gameTitle = current.title + (mode === 'offline' ? '（离线）' : this.readOnlySteam ? '（Steam 只读）' : '');
      }
    } catch (error) {
      this.closeSteamDescriptor();
      const prefix = mode === 'nativeSteam' ? '原生 Steam 会话失败' : '运行检查失败';
      this.result = prefix + ' · ' + (error as Error).message;
      hilog.error(0, 'Launcher', 'Session error %{public}s', JSON.stringify(error));
    } finally {
      this.testing = false;
    }
  }

  private closeSteamDescriptor(): void {
    if (!this.steam) return;
    fs.closeSync(this.steam.fd);
    this.steam = undefined;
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

  private async changeWindow(full: boolean): Promise<void> {
    const win = this.playerWindow;
    if (!win || this.changingWindow || full === this.fullscreen) return;
    this.changingWindow = true;
    try {
      if (full) {
        await win.maximize(window.MaximizePresentation.ENTER_IMMERSIVE);
      } else if (this.previousWindow === window.WindowStatusType.MAXIMIZE) {
        await win.maximize(window.MaximizePresentation.EXIT_IMMERSIVE);
      } else {
        await win.recover();
      }
      this.fullscreen = full;
      this.focusGame();
    } catch (error) {
      hilog.warn(0, 'Launcher', 'Display mode: %{public}s', (error as Error).message);
    } finally {
      this.changingWindow = false;
    }
  }

  private mode(): number {
    return !this.foreground ? 0 : this.recording ? 2 : this.panel ? 1 : 0;
  }

  private windowState(capture: number, visible: boolean = this.foreground): GameWindowState {
    let target = 0;
    if (visible && this.playerWindow) {
      try {
        this.screenId = this.playerWindow.getWindowProperties().displayId ?? this.screenId;
        if (this.fullscreen) {
          const screen = display.getDisplayByIdSync(this.screenId);
          target = requestedHz(visible, this.fullscreen, screen.supportedRefreshRates ?? [], screen.refreshRate);
        }
      } catch (error) {
        hilog.warn(0, 'Launcher', 'Display unavailable %{public}s', (error as Error).message);
      }
    }
    return launcher.windowState(capture, this.screenId, target);
  }

  private capture(state: GameWindowState): void {
    if (!this.mode()) return;
    const rows = rowsOf(state);
    if (this.panel) this.live = this.recent.update(state, rows, Date.now());
    if (this.record) {
      this.seconds = Math.floor((Date.now() - this.record.started) / 1000);
      if (this.record.append(state, rows)) this.finishRecord('达到录制上限');
    }
  }

  private togglePanel(): void {
    this.panel = !this.panel;
    this.recent = new RecentFrames();
    this.live = undefined;
    if (!this.recording) this.windowState(this.mode());
  }

  private showNotice(text: string): void {
    clearTimeout(this.clearNotice);
    this.notice = text;
    if (this.gameTitle) {
      this.clearNotice = setTimeout(() => { if (this.gameTitle) this.notice = ''; }, 6000);
    }
  }

  private toggleRecord(): void {
    if (this.recording) {
      this.stopRecord('手动停止');
      return;
    }
    try {
      const params = this.session.split('\n');
      const header: RecordHeader = { event: 'start', schema: 1, measurement: 'egl_swap_return',
        started: Date.now(), game: this.gameTitle,
        build: this.buildId, player: params[2], mode: params[5], system: deviceInfo.osFullName,
        device: deviceInfo.productModel, size: this.actual, columns };
      this.record = new PerformanceRecord(this.context.filesDir, header);
      this.notice = '';
      this.recording = true;
      this.seconds = 0;
      this.windowState(2);
    } catch (e) {
      this.showNotice('无法开始录制 · ' + (e as Error).message);
    }
  }

  private stopRecord(reason: string): void {
    if (!this.recording) return;
    this.capture(this.windowState(this.panel ? 1 : 0));
    this.finishRecord(reason);
  }

  private async finishRecord(reason: string): Promise<void> {
    const record = this.record;
    if (!record) return;
    this.record = undefined;
    this.recording = false;
    this.finalizing = true;
    try {
      const summary = await record.stop(reason);
      this.showNotice(reason + ' · ' + reportLine(summary));
    } catch (e) {
      this.showNotice('未完成录制 · ' + (e as Error).message);
    } finally {
      this.finalizing = false;
    }
  }

  private endCapture(reason: string): void {
    this.panel = false;
    this.stopRecord(reason);
    this.live = undefined;
    this.recent = new RecentFrames();
  }

  onPageHide(): void {
    if (this.gameTitle) {
      const state = this.windowState(0, false);
      if (this.recording) {
        this.capture(state);
        this.finishRecord('转入后台');
      }
      this.live = undefined;
      this.recent = new RecentFrames();
    }
    this.foreground = false;
  }

  onPageShow(): void {
    this.foreground = true;
  }

  private async returnToLibrary(): Promise<void> {
    this.closeSteamDescriptor();
    this.endCapture('游戏进程结束');
    this.gameTitle = '';
    this.input.release();
    const win = this.playerWindow;
    this.playerWindow = undefined;
    const restore = this.fullscreen;
    this.fullscreen = false;
    if (!win || !restore) return;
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
    const surface: Pixels = { width: Math.round(rect.surfaceWidth), height: Math.round(rect.surfaceHeight) };
    const plan = displayPlan(this.choices, this.resolution, customSize(this.customWidth, this.customHeight),
      surface, this.fullscreen);
    this.actual = dimensions(plan.initial);
    const config = [this.session, String(plan.initial.width), String(plan.initial.height),
      String(this.screenId), this.fullscreen ? '1' : '0', this.keepAspect ? '1' : '0',
      plan.modes.map((size: Pixels) => dimensions(size)).join(',')].join('\n');
    const rc = launcher.openWindow(id, config, this.steam?.appId ?? 0, this.steam?.fd ?? -1);
    this.closeSteamDescriptor();
    if (rc !== 0) {
      this.result = '游戏窗口创建失败 · ' + rc;
      this.returnToLibrary();
      return;
    }
    this.focusGame();
    this.poll = setInterval(() => {
      const state = this.windowState(this.mode());
      if (state.status === 1) this.capture(state);
      if (this.changingWindow) return;
      if (state.status !== 1) {
        clearInterval(this.poll);
        this.returnToLibrary();
        this.result = state.status < 0 ? '无法将窗口交给游戏进程' : sessionResult(this.session);
      } else if (state.mode && state.width > 0 && state.height > 0) {
        this.actual = dimensions(state);
        this.changeWindow(state.mode !== 3);
      }
    }, 250);
  }

  aboutToDisappear(): void {
    this.closeSteamDescriptor();
    clearInterval(this.poll);
    clearTimeout(this.clearNotice);
    if (this.gameTitle) {
      this.endCapture('关闭窗口');
      launcher.closeWindow();
    }
  }

  @Builder
  playerBar() {
    Row({ space: 8 }) {
      Text((this.readOnlySteam ? '只读，不保存进度  ·  ' : '') +
        (this.fullscreen ? '' : this.gameTitle + '  ·  ') + this.actual + '  ·  ARM64')
        .fontSize(this.fullscreen ? 13 : 17).fontColor('#EDF5FF').maxLines(1)
        .textOverflow({ overflow: TextOverflow.Ellipsis }).constraintSize({ maxWidth: '42%' })
        .id('gameInput').focusable(true).defaultFocus(true)
        .onBlur(() => this.input.release())
      if (!this.fullscreen) {
        Blank()
      }
      Button(this.panel ? '隐藏性能' : '性能').id('perf-panel').focusable(false)
        .fontSize(14).height(34).backgroundColor(this.panel ? '#197567' : '#26455E')
        .onClick(() => this.togglePanel())
      Button(this.recording ? '停止录制 ' + this.seconds + 's' : '开始录制').id('perf-record')
        .focusable(false).enabled(!this.finalizing).fontSize(14).height(34)
        .backgroundColor(this.recording ? '#A63846' : '#26455E').onClick(() => this.toggleRecord())
      Button('退出游戏').focusable(false).onClick(() => {
        this.endCapture('退出游戏');
        launcher.closeWindow();
      })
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
          .width('100%').height('100%').backgroundColor(Color.Black)
          .onMouse((event: MouseEvent) => {
            if (event.action === MouseAction.Press) this.focusGame();
            const density = this.getUIContext().vp2px(1);
            this.input.mouse(event, density, this.surface.width, this.surface.height);
          })
          if (this.panel && this.live) {
            PerformanceOverlay({ metrics: this.live })
              .position({ x: 12, y: this.fullscreen ? 60 : 12 }).hitTestBehavior(HitTestMode.None)
          }
          if (this.notice) {
            Text(this.notice).fontSize(13).fontColor('#EDF5FF').padding(10).borderRadius(10)
              .backgroundColor('#DB0C1521').align(Alignment.BottomStart)
              .position({ x: 12, y: '88%' }).hitTestBehavior(HitTestMode.None)
          }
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
  displayPanel() {
    Column({ space: 12 }) {
      Row({ space: 12 }) {
        Text('原生显示').fontSize(18).fontWeight(FontWeight.Medium).fontColor('#F3F8FF').layoutWeight(1)
        Text('全屏').fontSize(15).fontColor('#EDF5FF')
        Toggle({ type: ToggleType.Switch, isOn: this.launchFull })
          .id('display-full').selectedColor('#169984')
          .onChange((full: boolean) => { this.launchFull = full; this.saveDisplay(); })
        Text('保持宽高比').fontSize(15).fontColor('#EDF5FF')
        Toggle({ type: ToggleType.Switch, isOn: this.keepAspect })
          .id('display-fit').selectedColor('#169984')
          .onChange((fit: boolean) => { this.keepAspect = fit; this.saveDisplay(); })
      }.width('100%')
      Row({ space: 12 }) {
        Text('启动分辨率').fontSize(15).fontColor('#A8BDD2')
        Select(this.choices.map((c: DisplayChoice): SelectOption => { return { value: c.value }; }))
          .id('display-resolution').selected(this.choiceIndex())
          .value(this.choices[this.choiceIndex()]?.value ?? '自动')
          .layoutWeight(1).backgroundColor('#26455E').fontColor('#EDF5FF')
          .onSelect((index: number) => {
            this.resolution = this.choices[index].key;
            this.saveDisplay();
          })
      }.width('100%')
      if (this.resolution === 'custom') {
        Row({ space: 10 }) {
          TextInput({ text: this.customWidth, placeholder: '宽度' })
            .id('display-width').type(InputType.Number).maxLength(4).layoutWeight(1)
            .onChange((v: string) => { this.customWidth = v; this.saveDisplay(); })
          Text('×').fontColor('#EDF5FF')
          TextInput({ text: this.customHeight, placeholder: '高度' })
            .id('display-height').type(InputType.Number).maxLength(4).layoutWeight(1)
            .onChange((v: string) => { this.customHeight = v; this.saveDisplay(); })
        }.width('100%')
        if (!customSize(this.customWidth, this.customHeight)) {
          Text('宽度 320–8192，高度 200–8192，单位为像素。').fontSize(13).fontColor('#FFAB8E')
        }
      }
      Text(this.resolution === 'auto' ?
        '自动模式下，窗口按游戏区域大小渲染，全屏按屏幕宽高的 50% 渲染。' :
        '适用于所有原生启动方式。游戏可在运行中切换分辨率。')
        .fontSize(13).lineHeight(20).fontColor('#A8BDD2')
    }
    .enabled(!this.testing)
    .alignItems(HorizontalAlign.Start)
    .width('100%').padding(20).borderRadius(18).backgroundColor('#132336')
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
          Button(this.showHistory ? '收起性能记录' : '性能记录').id('perf-history')
            .enabled(!this.finalizing).fontSize(15).backgroundColor('#26455E')
            .onClick(() => { this.showHistory = !this.showHistory; })
        }
        .width('100%')
        if (this.notice) {
          Text(this.notice).fontSize(14).fontColor('#EDF5FF').width('100%')
        }
        if (this.showHistory) {
          PerformanceHistory()
        }
        this.displayPanel()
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
            Text(plan.game.exe + '  ·  ' + plan.game.managed + ' 个程序集  ·  ' + plan.game.plugins.length + ' 个原生插件' +
              (plan.steamPlugins.present ? '（含 Steam）' : ''))
              .fontColor('#C1CFDD').fontSize(14)
            Text('构建标识  ' + (plan.game.build || plan.game.id.substring(0, 16)))
              .fontSize(13).fontColor('#A8BDD2')
            Text(describePlan(plan)).fontSize(14).fontColor('#A8BDD2').lineHeight(21)
            Flex({ wrap: FlexWrap.Wrap, space: { main: LengthMetrics.vp(10), cross: LengthMetrics.vp(8) } }) {
              if (plan.actions.includes('recompiled')) {
                Button('重编译启动实验')
                  .enabled(!this.testing && !this.scanning)
                  .fontSize(15).backgroundColor('#26455E').fontColor('#E7F8FF')
                  .onClick(() => this.testGame(plan.game, 'recompiled'))
              }
              if (plan.actions.includes('native')) {
                Button('原生启动')
                  .enabled(!this.testing && !this.scanning)
                  .fontSize(15).backgroundColor('#50E3C2').fontColor('#0C1521')
                  .onClick(() => this.testGame(plan.game, 'native'))
              }
              if (plan.actions.includes('offline')) {
                Button('原生离线启动')
                  .enabled(!this.testing && !this.scanning)
                  .fontSize(15).backgroundColor('#26455E').fontColor('#E7F8FF')
                  .onClick(() => this.testGame(plan.game, 'offline'))
              }
              if (plan.actions.includes('nativeSteam')) {
                Button('原生 + Steam 只读')
                  .id('native-steam-' + plan.game.id)
                  .enabled(!this.testing && !this.scanning)
                  .fontSize(15).backgroundColor('#126458').fontColor('#E7F8FF')
                  .onClick(() => this.testGame(plan.game, 'nativeSteam'))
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
            }
            if (plan.actions.includes('nativeSteam')) {
              Text('原生 Steam 需要配套 HMDeck 授权。只能读取已有进度，无法保存新进度。')
                .fontSize(14).fontColor('#FFCC9B')
            }
            if (plan.actions.includes('offline')) {
              Text('原生离线启动会告知游戏 Steam 不可用。仅使用本地存档，无云同步和成就。')
                .fontSize(13).fontColor('#A8BDD2')
            }
            if (this.testedId === plan.game.id) {
              Text(this.result).fontSize(14).lineHeight(21)
                .fontColor(this.result.startsWith('通过') ? '#50E3C2' : '#FFCC9B')
            }
          }
          .alignItems(HorizontalAlign.Start)
          .width('100%').padding(22).borderRadius(18).backgroundColor('#132336')
        }, (item: RuntimePlan) => JSON.stringify([item.game.id, item.game.data, item.game.exe, item.game.sourceUri,
          item.game.hasAddressables, item.game.hasAssetBundles, item.actions]))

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

        Text('资源转换需要额外空间。原生启动和原生离线启动使用独立的本地存档，退出前请在游戏内保存。')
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
