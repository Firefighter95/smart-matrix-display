import type {
  DeviceConfig,
  DeviceDiagnostics,
  DeviceStatus,
  AudioStatus,
  DisplayEvent,
  DisplayProfile,
  EventHistoryEntry,
  EventInput,
  LayoutModel,
  LogEntry,
  Message,
} from '../../../shared/schemas/models';

export type MockScenario = 'wifiOffline' | 'ntpError' | 'displayOffline' | 'apiError';

export interface WifiInfo {
  connected: boolean;
  apMode: boolean;
  apSsid: string;
  ssid: string;
  ip: string;
  hostname: string;
}

export interface WifiUpdate {
  ssid: string;
  password: string;
  hostname: string;
}

export interface DeviceApi {
  getSecurity(): Promise<ApiSecurityInfo>;
  configureSecurity(input: { required: boolean; token?: string }, adminToken: string): Promise<ApiSecurityInfo>;
  authenticate(token: string): Promise<void>;
  forgetAccessToken(): void;
  getStatus(): Promise<DeviceStatus>;
  getAudioStatus(): Promise<AudioStatus>;
  startAssist(): Promise<AudioStatus>;
  stopAssist(): Promise<AudioStatus>;
  playAudioTest(): Promise<AudioStatus>;
  setVolume(volume: number): Promise<AudioStatus>;
  getWifi(): Promise<WifiInfo>;
  updateWifi(input: WifiUpdate): Promise<void>;
  getConfig(): Promise<DeviceConfig>;
  updateConfig(patch: Partial<DeviceConfig>): Promise<DeviceConfig>;
  sendMessage(message: Message): Promise<Message>;
  sendEvent(event: EventInput): Promise<DisplayEvent>;
  clearDisplay(): Promise<void>;
  skipEvent(): Promise<void>;
  reboot(): Promise<void>;
  getLogs(): Promise<LogEntry[]>;
  getLayouts(): Promise<LayoutModel[]>;
  saveLayout(layout: LayoutModel): Promise<LayoutModel>;
  deleteLayout(layoutId: string): Promise<void>;
  getEventHistory(): Promise<EventHistoryEntry[]>;
  getProfiles(): Promise<DisplayProfile[]>;
  updateProfile(profile: DisplayProfile): Promise<DisplayProfile>;
  getDiagnostics(): Promise<DeviceDiagnostics>;
  subscribe(listener: () => void): () => void;
}

export interface ApiSecurityInfo {
  version: number;
  required: boolean;
  configured: boolean;
  healthy: boolean;
  adminConfigured: boolean;
  recoveryProtected: boolean;
  transport: string;
}

export interface MockDeviceApi extends DeviceApi {
  mode: 'mock';
  setScenario(scenario: MockScenario, enabled: boolean): void;
  resetMock(): void;
}
