export interface NativeSystemInfo {
  machine: string;
  pageSize: number;
}

export const getSystemInfo: () => NativeSystemInfo;
export const isRunning: (pid: number) => boolean;
export const openWindow: (surface: string, params: string) => number;
export const closeWindow: () => number;
export const windowState: () => number;
export const sendInput: (mouse: number, action: number, code: number, x: number, y: number) => number;
export const scanLibrary: (directory: string) => string;
