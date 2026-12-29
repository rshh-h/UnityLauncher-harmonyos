// All native launch paths pass the same sorted pixel sizes to Unity.
export interface Pixels {
  width: number;
  height: number;
}

export interface DisplayChoice {
  key: string;
  value: string;
  size?: Pixels;
}

export interface DisplayPlan {
  initial: Pixels;
  modes: Pixels[];
}

// A refresh request follows the actual foreground window, independent of recording.
export function requestedHz(foreground: boolean, full: boolean, supported: number[], current: number): number {
  if (!foreground || !full) return 0;
  let best = 0;
  for (const hz of supported) best = Math.max(best, hz);
  if (!best) best = current;
  return best > 60 ? Math.round(best) : 0;
}

export function dimensions(size: Pixels): string {
  return size.width + 'x' + size.height;
}

export function customSize(width: string, height: string): Pixels | undefined {
  if (!/^\d+$/.test(width) || !/^\d+$/.test(height)) return undefined;
  const w = Number(width);
  const h = Number(height);
  if (w < 320 || h < 200 || w > 8192 || h > 8192) return undefined;
  return { width: w, height: h };
}

function scaled(screen: Pixels, percent: number): Pixels {
  return { width: Math.round(screen.width * percent / 100), height: Math.round(screen.height * percent / 100) };
}

export function displayChoices(screen: Pixels): DisplayChoice[] {
  const choices: DisplayChoice[] = [{ key: 'auto', value: '自动' }];
  for (const percent of [100, 75, 50, 40]) {
    const size = scaled(screen, percent);
    choices.push({ key: percent + '%', value: percent + '%   ·   ' + dimensions(size), size });
  }
  const desktop: Pixels[] = [
    { width: 2560, height: 1440 }, { width: 1920, height: 1200 }, { width: 1920, height: 1080 },
    { width: 1600, height: 900 }, { width: 1280, height: 800 }, { width: 1280, height: 720 },
    { width: 1024, height: 768 }, { width: 800, height: 600 }
  ];
  for (const size of desktop) {
    const key = dimensions(size);
    if (size.width <= screen.width && size.height <= screen.height &&
      !choices.some((item: DisplayChoice) => item.size !== undefined && dimensions(item.size) === key)) {
      choices.push({ key, value: key, size });
    }
  }
  choices.push({ key: 'custom', value: '自定义' });
  return choices;
}

export function displayPlan(choices: DisplayChoice[], key: string, custom: Pixels | undefined,
  surface: Pixels, fullscreen: boolean): DisplayPlan {
  const choice = choices.find((c: DisplayChoice) => c.key === key);
  const fallback = fullscreen ? choices.find((c: DisplayChoice) => c.key === '50%')?.size : surface;
  const initial = key === 'custom' ? custom : choice?.size ?? fallback;
  if (!initial) throw new Error('请填写有效的自定义分辨率。');
  const modes: Pixels[] = [initial];
  for (const c of choices) {
    const size = c.size;
    if (size && dimensions(size) !== dimensions(initial)) modes.push(size);
  }
  modes.sort((a: Pixels, b: Pixels) => a.width - b.width || a.height - b.height);
  return { initial, modes };
}
