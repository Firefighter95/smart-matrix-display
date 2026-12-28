export class ApiAuthenticationError extends Error {
  constructor() { super('Voer de API-sleutel van dit display in.'); }
}

export const validAccessToken = (token: string) => /^[a-f0-9]{64}$/.test(token);

export const generateAccessToken = () => {
  const bytes = new Uint8Array(32);
  crypto.getRandomValues(bytes);
  return Array.from(bytes, (byte) => byte.toString(16).padStart(2, '0')).join('');
};
