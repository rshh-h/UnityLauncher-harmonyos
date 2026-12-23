export interface NativeSystemInfo {
  machine: string;
  pageSize: number;
}

export const getSystemInfo: () => NativeSystemInfo;
export const isRunning: (pid: number) => boolean;
export const scanLibrary: (directory: string) => string;
