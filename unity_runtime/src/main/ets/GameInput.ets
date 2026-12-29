import launcher from 'liblauncher.so';

// HarmonyOS KeyCode ranges and their Android KeyEvent counterparts.
function androidKey(code: number): number {
  if (code >= 2000 && code <= 2016) return code - 1993;
  if (code >= 2017 && code <= 2065) return code - 1988;
  if (code >= 2066 && code <= 2067) return code - 1985;
  if (code >= 2068 && code <= 2069) return code - 1976;
  if (code >= 2070 && code <= 2122) return code - 1959;
  return 0;
}

export class GameInput {
  private keys: Set<number> = new Set<number>();
  private buttons: number = 0;
  private width: number = 0;
  private height: number = 0;
  private x: number = 0;
  private y: number = 0;

  key(event: KeyEvent): boolean {
    const code = androidKey(event.keyCode);
    if (!code) return false;
    const down = event.type === KeyType.Down;
    if (this.keys.has(code) === down) return true;
    if (down) {
      this.keys.add(code);
    } else {
      this.keys.delete(code);
    }
    let meta = 0;
    if (this.keys.has(59) || this.keys.has(60)) meta |= 1;
    if (this.keys.has(57) || this.keys.has(58)) meta |= 2;
    if (this.keys.has(113) || this.keys.has(114)) meta |= 4096;
    launcher.sendInput(0, down ? 0 : 1, code, meta, 0);
    return true;
  }

  mouse(event: MouseEvent, density: number, width: number, height: number): void {
    this.width = width;
    this.height = height;
    this.x = Math.round(event.x * density);
    this.y = Math.round(event.y * density);
    let action = this.buttons ? 2 : 7;
    const mask: number = event.button === MouseButton.Left ? 1 : event.button === MouseButton.Right ? 2 :
      event.button === MouseButton.Middle ? 4 : 0;
    if (event.action === MouseAction.Press) {
      if (!mask) return;
      action = this.buttons ? 2 : 0;
      this.buttons |= mask;
    } else if (event.action === MouseAction.Release) {
      if (!mask) return;
      this.buttons &= ~mask;
      action = this.buttons ? 2 : 1;
    }
    launcher.sendInput(1, action, this.buttons, this.x, this.y, this.width, this.height);
  }

  release(): void {
    this.keys.forEach((key: number) => { launcher.sendInput(0, 1, key, 0, 0); });
    this.keys.clear();
    if (this.buttons) launcher.sendInput(1, 1, 0, this.x, this.y, this.width, this.height);
    this.buttons = 0;
  }
}
