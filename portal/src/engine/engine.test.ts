import { describe, expect, it } from 'vitest';
import type { DeviceStatus, DisplayEvent } from '../../../shared/schemas/models';
import { EventEngine } from './eventEngine';
import { createDefaultLayouts, validateLayout } from './layouts';
import { migrateClockToLayout } from './migrations';
import { horizontalScrollWindow, weatherCodeColor, weatherForecastSummary, weatherMetricsSummary } from '../preview/renderers';
import { evaluateRules } from './rules';
import { resolveVariables } from './variables';

const status: DeviceStatus = {
  online: true, mode: 'CLOCK', brightness: 25, wifiRssi: -50, uptime: 1, timeSynced: true,
  firmware: 'test', resolution: '128x64', ip: '127.0.0.1', hostname: 'test', heapFree: 1, psramFree: 1, displayEnabled: true,
  weather: { source: 'home_assistant', condition: 'sunny', temperatureC: 17.8, windSpeedKph: 18, observedAt: '2026-09-11T10:00:00.000Z' },
};

describe('layout and variable contracts', () => {
  it('provides valid default 128x64 layouts', () => {
    expect(createDefaultLayouts().every((layout) => validateLayout(layout).length === 0)).toBe(true);
  });

  it('uses black P1/P2 layouts with inset two-pixel borders and preserves the generic border', () => {
    const layouts = createDefaultLayouts();
    for (const id of ['p2000-fire-p1', 'p2000-fire-p2', 'p2000-generic']) {
      const layout = layouts.find((item) => item.id === id);
      const border = layout?.elements.find((item) => item.id === 'border');
      const fire = id !== 'p2000-generic';
      expect(border?.properties?.strokeWidth).toBe(fire ? 2 : 3);
      expect(border && { x: border.x, y: border.y, width: border.width, height: border.height }).toEqual(fire ? { x: 1, y: 1, width: 126, height: 62 } : { x: 4, y: 4, width: 120, height: 56 });
      if (fire) {
        expect(layout?.elements.find((item) => item.id === 'background')?.backgroundColor).toBe('#000000');
        expect(border?.color).toBe(id === 'p2000-fire-p1' ? '#FF0000' : '#FF8C00');
      }
      expect(layout?.elements.filter((item) => item.type === 'dynamic_text').every((item) => item.x >= 7 && item.y >= 7 && item.x + item.width <= 121 && item.y + item.height <= 57)).toBe(true);
    }
  });

  it('keeps the weather clock inside the bezel and uses a clean code-colored summary', () => {
    const weatherLayout = createDefaultLayouts().find((layout) => layout.id === 'clock-weather');
    expect(weatherLayout?.elements.map((item) => item.id)).toEqual(['time', 'date', 'weather-summary', 'forecast-summary', 'weather-metrics']);
    expect(weatherLayout?.elements.find((item) => item.id === 'weather-summary')?.properties?.colorFromWeatherCode).toBe(true);
    expect(weatherLayout?.elements.find((item) => item.id === 'weather-summary')?.dataSource?.path).toBe('description');
    expect(weatherLayout?.elements.find((item) => item.id === 'weather-metrics')?.dataSource?.path).toBe('metricsSummary');
    expect(weatherLayout?.elements.find((item) => item.id === 'forecast-summary')?.overflow).toBe('horizontal_scroll');
    expect(weatherLayout?.elements.find((item) => item.id === 'weather-metrics')?.overflow).toBe('horizontal_scroll');
    expect(weatherLayout?.elements.every((item) => item.x >= 4 && item.x + item.width <= 124 && item.y >= 4 && item.y + item.height <= 60)).toBe(true);
    expect(weatherCodeColor({ source: 'home_assistant', condition: 'cloudy', weatherCode: 'Groen', temperatureC: 13.9, observedAt: 'now' })).toBe('#72E6A8');
    expect(weatherCodeColor({ source: 'home_assistant', condition: 'cloudy', weatherCode: 'Oranje', temperatureC: 13.9, observedAt: 'now' })).toBe('#FF8C00');
  });

  it('scrolls the complete forecast and places wind direction before its speed', () => {
    const weather = { source: 'home_assistant' as const, condition: 'rainy', temperatureC: 17, windSpeedKph: 33.12, windDirection: 'WZW', precipitationTodayProbability: 0, precipitationTomorrowProbability: 0, forecast: 'In de loop van de middag en avond enige tijd regen.', observedAt: 'now' };
    expect(weatherForecastSummary(weather)).toBe('In de loop van de middag en avond enige tijd regen.');
    expect(weatherMetricsSummary(weather)).toBe('17C WZW 9.2m/s V0 M0');
    const text = 'DEZE TEKST IS LANGER DAN HET VENSTER';
    expect(horizontalScrollWindow(text, 20, 0)).toHaveLength(20);
    expect(horizontalScrollWindow(text, 20, 249)).toBe(horizontalScrollWindow(text, 20, 0));
    expect(horizontalScrollWindow(text, 20, 250)).not.toBe(horizontalScrollWindow(text, 20, 0));
    expect(horizontalScrollWindow(text, 20, 500)).not.toBe(horizontalScrollWindow(text, 20, 250));
  });

  it('migrates clock blocks without leaving the matrix', () => {
    const migrated = migrateClockToLayout({ layout: 'builder', use24Hour: true, showSeconds: false, showDate: true, timeColor: '#fff', dateColor: '#fff', dividerColor: '#fff', backgroundColor: '#000', showStatusIndicator: true, timezone: 'Europe/Amsterdam', elements: [{ id: 'fault', enabled: true, x: 3, y: 57, scale: 1 }] });
    expect(validateLayout(migrated)).toEqual([]);
    expect(migrated.elements[0].type).toBe('dynamic_text');
  });

  it('resolves missing variables to a safe fallback', () => {
    const event: DisplayEvent = { id: 'e1', source: 'p2000', type: 'dispatch', priority: 90, duration: 20, createdAt: '2026-09-11T10:00:00.000Z', expiresAt: '2026-09-11T10:00:20.000Z', interruptible: true, resumeAllowed: true, payload: { place: 'Swifterbant' } };
    expect(resolveVariables('{{place}} {{missing}}', { event, status }, '--')).toBe('Swifterbant --');
  });
});

describe('rule engine', () => {
  it('matches P2000 capcodes and changes the event', () => {
    const event: DisplayEvent = { id: 'e1', source: 'p2000', type: 'dispatch', priority: 90, duration: 30, createdAt: '2026-09-11T10:00:00.000Z', expiresAt: '2026-09-11T10:00:30.000Z', interruptible: true, resumeAllowed: true, payload: { capcodes: ['0700370'] } };
    const result = evaluateRules(event, [{ id: 'fire', name: 'Brandweer', enabled: true, order: 0, conditions: [{ field: 'payload', operator: 'contains', path: 'capcodes', value: '0700370' }], actions: [{ type: 'select_layout', value: 'p2000-fire' }, { type: 'override_priority', value: 100 }] }]);
    expect(result.matchedRuleIds).toEqual(['fire']);
    expect(result.event?.layoutId).toBe('p2000-fire');
    expect(result.event?.priority).toBe(100);
  });
});

describe('event engine', () => {
  it('interrupts HA with P2000, resumes HA and returns to idle', () => {
    let time = Date.parse('2026-09-11T10:00:00.000Z');
    const engine = new EventEngine({ now: () => new Date(time) });
    engine.receive({ source: 'home_assistant', type: 'message', priority: 50, duration: 100, payload: { title: 'HA', message: 'KLAAR' } });
    const urgent = engine.receive({ source: 'p2000', type: 'dispatch', priority: 90, duration: 10, layoutId: 'p2000-fire', payload: { description: 'Brand' } });
    expect(urgent.result).toBe('DISPLAYED');
    expect(engine.currentEvent?.source).toBe('p2000');
    time += 11_000;
    engine.tick();
    expect(engine.currentEvent?.source).toBe('home_assistant');
    expect(engine.eventHistory.some((entry) => entry.result === 'RESUMED')).toBe(true);
    time += 100_000;
    engine.tick();
    expect(engine.currentEvent).toBeUndefined();
  });

  it('bounds a full queue and expires stale entries', () => {
    let time = Date.parse('2026-09-11T10:00:00.000Z');
    const engine = new EventEngine({ maxQueue: 2, now: () => new Date(time) });
    engine.receive({ source: 'portal', type: 'message', priority: 100, duration: 5, payload: {} });
    engine.receive({ source: 'portal', type: 'message', priority: 2, ttl: 5, duration: 5, payload: {} });
    engine.receive({ source: 'portal', type: 'message', priority: 3, ttl: 5, duration: 5, payload: {} });
    expect(engine.queueLength).toBe(2);
    time += 6_000;
    engine.tick();
    expect(engine.queueLength).toBe(0);
    expect(engine.eventHistory.some((entry) => entry.result === 'EXPIRED')).toBe(true);
  });
});

describe('layout switches', () => {
  it('resumes remaining time, keeps held switches and cancels individual events', () => {
    let ms = 0;
    const engine = new EventEngine({ now: () => new Date(ms) });
    const bell = { id: 'bell', source: 'home_assistant' as const, type: 'layout', priority: 60, duration: 15 };
    engine.receive(bell);
    ms += 5000;
    engine.receive({ ...bell, id: 'door', priority: 70, hold: true });
    engine.receive(bell);
    expect(engine.queueLength).toBe(1);
    ms += 25000;
    engine.tick();
    expect(engine.currentEvent?.id).toBe('door');
    engine.cancel('door');
    ms += 9999;
    engine.tick();
    expect(engine.currentEvent?.id).toBe('bell');
    ms++;
    engine.tick();
    expect(engine.currentEvent).toBeUndefined();
  });

  it('keeps older pending events on equal priority overflow', () => {
    const engine = new EventEngine({ maxQueue: 1 });
    const event = { source: 'portal' as const, type: 'layout' };
    engine.receive(event);
    engine.receive({ ...event, id: 'first' });
    expect(engine.receive(event).result).toBe('FAILED');
    engine.skip();
    expect(engine.currentEvent?.id).toBe('first');
  });
});
