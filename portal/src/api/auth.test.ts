import { afterEach, describe, expect, it, vi } from 'vitest';
import { Esp32DeviceApi } from './esp32DeviceApi';
import { ApiAuthenticationError, generateAccessToken, validAccessToken } from './auth';

const token = 'a'.repeat(64), other = 'b'.repeat(64), admin = 'c'.repeat(64);
afterEach(() => vi.unstubAllGlobals());
const response = (body: object, status = 200) => new Response(JSON.stringify(body), { status });

describe('portal API credentials', () => {
  it('generates and validates fresh credentials', () => {
    const one = generateAccessToken(), two = generateAccessToken();
    expect(validAccessToken(one)).toBe(true);
    expect(one).not.toBe(two);
    expect(validAccessToken('A'.repeat(64))).toBe(false);
    expect(validAccessToken('short')).toBe(false);
  });

  it('keeps existing clients usable without a token', async () => {
    const fetch = vi.fn().mockResolvedValue(response({ online: true }));
    vi.stubGlobal('fetch', fetch);
    await new Esp32DeviceApi().getStatus();
    expect(fetch.mock.calls[0][1].headers['X-Smart-Matrix-Token']).toBeUndefined();
  });

  it('requires verification before using a credential and forgets it on demand', async () => {
    const fetch = vi.fn().mockImplementation(() => Promise.resolve(response({ online: true })));
    vi.stubGlobal('fetch', fetch);
    const api = new Esp32DeviceApi();
    await api.authenticate(token);
    expect(fetch.mock.calls[0][0]).toBe('/api/v1/security/verify');
    await api.getConfig();
    expect(fetch.mock.lastCall?.[1].headers['X-Smart-Matrix-Token']).toBe(token);
    api.forgetAccessToken();
    await api.getStatus();
    expect(fetch.mock.lastCall?.[1].headers['X-Smart-Matrix-Token']).toBeUndefined();
  });

  it('restores the previous credential after a failed login', async () => {
    const fetch = vi.fn().mockImplementation((_path, input) => Promise.resolve(response({}, input.headers['X-Smart-Matrix-Token'] === other ? 401 : 200)));
    vi.stubGlobal('fetch', fetch);
    const api = new Esp32DeviceApi();
    await api.authenticate(token);
    await expect(api.authenticate(other)).rejects.toBeInstanceOf(ApiAuthenticationError);
    await api.getStatus();
    expect(fetch.mock.lastCall?.[1].headers['X-Smart-Matrix-Token']).toBe(token);
  });

  it('sends the administrator credential only to security management', async () => {
    const fetch = vi.fn().mockImplementation(() => Promise.resolve(response({ version: 1, required: false })));
    vi.stubGlobal('fetch', fetch);
    const api = new Esp32DeviceApi();
    await api.configureSecurity({ token, required: false }, admin);
    expect(fetch.mock.calls[0][1].headers['X-Smart-Matrix-Admin-Token']).toBe(admin);
    await api.getStatus();
    expect(fetch.mock.lastCall?.[1].headers['X-Smart-Matrix-Admin-Token']).toBeUndefined();
    expect(fetch.mock.lastCall?.[1].headers['X-Smart-Matrix-Token']).toBe(token);
  });

  it('rejects malformed credentials without sending them', async () => {
    const fetch = vi.fn(); vi.stubGlobal('fetch', fetch);
    const api = new Esp32DeviceApi();
    await expect(api.authenticate('short')).rejects.toThrow();
    await expect(api.configureSecurity({ token: 'bad', required: true }, admin)).rejects.toThrow();
    expect(fetch).not.toHaveBeenCalled();
  });
});
