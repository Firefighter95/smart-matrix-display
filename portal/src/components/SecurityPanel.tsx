import { useEffect, useState, type FormEvent } from 'react';
import type { ApiSecurityInfo, DeviceApi } from '../api/deviceApi';
import { generateAccessToken } from '../api/auth';
import { Button, StatusBadge } from './Ui';

export function SecurityPanel({ api }: { api: DeviceApi }) {
  const [info, setInfo] = useState<ApiSecurityInfo>();
  const [admin, setAdmin] = useState('');
  const [token, setToken] = useState('');
  const [required, setRequired] = useState(false);
  const [confirmed, setConfirmed] = useState(false);
  const [showToken, setShowToken] = useState(false);
  const [saving, setSaving] = useState(false);
  const [message, setMessage] = useState('');
  useEffect(() => {
    let active = true;
    void api.getSecurity().then((next) => {
      if (active) { setInfo(next); setRequired(next.required); }
    }).catch(() => { if (active) setMessage('Deze firmware biedt nog geen beveiligingsbeheer.'); });
    return () => { active = false; };
  }, [api]);

  const save = async (event: FormEvent) => {
    event.preventDefault();
    if (required && !confirmed) return;
    setSaving(true);
    try {
      const next = await api.configureSecurity({ required, ...(token ? { token } : {}) }, admin);
      setInfo(next); setRequired(next.required); setToken(''); setAdmin(''); setConfirmed(false);
      setMessage(next.required ? 'De API-sleutel is nu verplicht.' : 'Compatibiliteitsmodus opgeslagen. Bestaande clients blijven werken.');
    } catch (error) { setMessage(error instanceof Error ? error.message : 'Opslaan mislukt.'); }
    finally { setSaving(false); }
  };
  const downloadToken = () => {
    const url = URL.createObjectURL(new Blob([token + '\n'], { type: 'text/plain' }));
    const anchor = document.createElement('a');
    anchor.href = url; anchor.download = 'smart-matrix-api.key'; anchor.click();
    window.setTimeout(() => URL.revokeObjectURL(url), 1000);
  };
  return <section className="panel">
    <div className="panel-heading"><div><span className="eyebrow">TOEGANG</span><h2>API-beveiliging</h2></div><StatusBadge tone={info?.required ? 'success' : 'warning'}>{info?.required ? 'Sleutel verplicht' : 'Compatibiliteit'}</StatusBadge></div>
    <p>{info?.required ? 'De portal en Home Assistant gebruiken de API-sleutel.' : 'Bestaande clients werken zonder sleutel. Gebruik deze modus alleen op een vertrouwd netwerk.'}</p>
    <p>De verbinding gebruikt HTTP. Een sleutel versleutelt het netwerkverkeer niet.</p>
    {info?.version === 1 && <div className="details-list"><div><span>Sleutel opgeslagen</span><strong>{info.configured ? 'Ja' : 'Nee'}</strong></div><div><span>Herstelnetwerk met wifiwachtwoord</span><strong>{info.recoveryProtected ? 'Ja' : 'Niet beschikbaar'}</strong></div></div>}
    {info?.required && <Button onClick={() => api.forgetAccessToken()}>Sleutel vergeten in dit tabblad</Button>}
    {info?.adminConfigured && <details><summary>Toegang instellen of herstellen</summary><form className="form-grid" onSubmit={(event) => void save(event)}>
      <label className="field"><span>Beheersleutel (OTA)</span><input type="password" required autoComplete="off" value={admin} pattern="[a-f0-9]{64}" onChange={(event) => setAdmin(event.target.value)} /></label>
      <label className="field"><span>{info.configured ? 'Nieuwe API-sleutel, of leeg om te behouden' : 'Nieuwe API-sleutel'}</span><input type={showToken ? 'text' : 'password'} required={!info.configured} autoComplete="off" value={token} pattern="[a-f0-9]{64}" onChange={(event) => setToken(event.target.value)} /></label>
      <div className="form-actions"><Button type="button" onClick={() => { setToken(generateAccessToken()); setConfirmed(false); }}>Sleutel genereren</Button><Button type="button" disabled={!token} onClick={downloadToken}>Sleutel opslaan</Button><label><input type="checkbox" checked={showToken} onChange={(event) => setShowToken(event.target.checked)} /> Sleutel tonen</label></div>
      <label><input type="checkbox" checked={required} onChange={(event) => { setRequired(event.target.checked); setConfirmed(false); }} /> API-sleutel verplicht stellen</label>
      {required && <label><input type="checkbox" checked={confirmed} onChange={(event) => setConfirmed(event.target.checked)} /> Ik heb de sleutel bewaard en ingesteld in Home Assistant en mijn andere clients.</label>}
      <div className="form-actions"><Button type="submit" variant="primary" disabled={saving || (required && !confirmed)}>{saving ? 'Opslaan…' : 'Toegang opslaan'}</Button></div>
    </form></details>}
    {message && <p role="status">{message}</p>}
  </section>;
}

export function AccessPanel({ api, onUnlock }: { api: DeviceApi; onUnlock: () => void }) {
  const [token, setToken] = useState('');
  const [error, setError] = useState('');
  const [busy, setBusy] = useState(false);
  const unlock = async (event: FormEvent) => {
    event.preventDefault(); setBusy(true); setError('');
    try { await api.authenticate(token); setToken(''); onUnlock(); }
    catch (cause) { setError(cause instanceof Error ? cause.message : 'Aanmelden mislukt.'); }
    finally { setBusy(false); }
  };
  return <div className="page-stack"><section className="panel"><h1>Display ontgrendelen</h1><p>De sleutel blijft alleen in het geheugen van dit tabblad. Na herladen voer je hem opnieuw in.</p><form className="form-grid" onSubmit={(event) => void unlock(event)}><label className="field"><span>API-sleutel</span><input type="password" autoComplete="off" required pattern="[a-f0-9]{64}" value={token} onChange={(event) => setToken(event.target.value)} /></label><Button variant="primary" type="submit" disabled={busy}>{busy ? 'Controleren…' : 'Ontgrendelen'}</Button></form>{error && <p role="alert">{error}</p>}</section><SecurityPanel api={api} /></div>;
}
