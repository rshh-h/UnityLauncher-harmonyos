export interface NativeSystemInfo {
  machine: string;
  pageSize: number;
}

export const getSystemInfo: () => NativeSystemInfo;
export const scanLibrary: (directory: string) => string;
