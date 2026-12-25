import { UIAbility, Want } from '@kit.AbilityKit';
import { acceptSteam, cancelSteam } from '../pages/Steam';
import { window } from '@kit.ArkUI';
import { hilog } from '@kit.PerformanceAnalysisKit';

export default class EntryAbility extends UIAbility {
  onNewWant(want: Want): void {
    acceptSteam(want);
  }

  onDestroy(): void {
    cancelSteam();
  }

  onWindowStageCreate(windowStage: window.WindowStage): void {
    windowStage.loadContent('pages/Index', (error) => {
      if (error.code) {
        hilog.error(0, 'Launcher', 'Failed to load main page: %{public}s', error.message);
      }
    });
  }
}
