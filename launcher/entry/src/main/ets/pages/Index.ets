import { deviceInfo } from '@kit.BasicServicesKit';
import { hilog } from '@kit.PerformanceAnalysisKit';
import launcher from 'liblauncher.so';

@Entry
@Component
struct Index {
  @State private connected: boolean = false;
  @State private machine: string = '—';
  @State private pageSize: string = '—';
  @State private lastCheck: string = '';

  aboutToAppear(): void {
    this.checkNative();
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

  build() {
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

        Text('当前版本仅检查 ArkUI 与 C++ 的连接，尚未接入 Unity。')
          .fontSize(14)
          .lineHeight(22)
          .fontColor('#A8BDD2')
          .width('100%')
      }
      .width('100%')
      .constraintSize({ maxWidth: 660 })
      .padding({ left: 24, right: 24, top: 32, bottom: 32 })
    }
    .width('100%')
    .height('100%')
    .backgroundColor($r('app.color.window_background'))
  }
}
