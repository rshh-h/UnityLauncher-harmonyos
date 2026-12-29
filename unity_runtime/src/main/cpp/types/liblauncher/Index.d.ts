export interface NativeSystemInfo {
  machine: string;
  pageSize: number;
}

export const getSystemInfo: () => NativeSystemInfo;
export const isRunning: (pid: number) => boolean;
export const openWindow: (surface: string, params: string, pluginChannel?: number) => number;
export const closeWindow: () => number;
export interface GameWindowState {
  status: number;
  presented: number;
  width: number;
  height: number;
  mode: number;
  displayHz: number;
  rssKiB: number;
  dropped: number;
  errors: number;
  samples?: Float64Array;
}
export const windowState: (capture: number, screenId: number, targetHz: number) => GameWindowState;
export const sendInput: (mouse: number, action: number, code: number, x: number, y: number, viewWidth?: number, viewHeight?: number) => number;
export const scanLibrary: (directory: string) => string;
