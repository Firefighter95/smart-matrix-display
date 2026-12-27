import type { DisplayEvent, EventHistoryEntry, EventInput, EventResult, DisplayRule } from '../../../shared/schemas/models';
import { evaluateRules } from './rules';

export interface EventEngineSnapshot {
  current?: DisplayEvent;
  queue: DisplayEvent[];
  history: EventHistoryEntry[];
  suspended: DisplayEvent[];
}

const clone = <T,>(value: T): T => structuredClone(value);

export class EventEngine {
  private current?: DisplayEvent;
  private queue: DisplayEvent[] = [];
  private remaining = new Map<string, number>();
  private started = 0;
  private history: EventHistoryEntry[] = [];
  private readonly maxQueue: number;
  private readonly maxHistory: number;
  private readonly rules: DisplayRule[];
  private clock: () => Date;

  constructor(options: { maxQueue?: number; maxHistory?: number; rules?: DisplayRule[]; now?: () => Date } = {}) {
    this.maxQueue = Math.max(1, options.maxQueue ?? 8);
    this.maxHistory = Math.max(1, options.maxHistory ?? 40);
    this.rules = options.rules ?? [];
    this.clock = options.now ?? (() => new Date());
  }

  private record(event: DisplayEvent, result: EventResult, detail?: string) {
    this.history = [{ event: { ...clone(event), previewLayout: undefined }, result, timestamp: this.clock().toISOString(), detail }, ...this.history].slice(0, this.maxHistory);
  }

  private normalize(input: EventInput): DisplayEvent {
    const createdAt = input.createdAt ?? this.clock().toISOString();
    const duration = Math.max(1, Math.min(86400, input.duration ?? 20));
    return {
      id: input.id ?? `${input.source}-${Date.parse(createdAt)}-${Math.random().toString(16).slice(2, 8)}`,
      source: input.source,
      type: input.type,
      priority: Math.max(0, Math.min(100, input.priority ?? 50)),
      layoutId: input.layoutId,
      duration,
      createdAt,
      expiresAt: input.expiresAt ?? new Date(Date.parse(createdAt) + (input.ttl ?? duration + 300) * 1000).toISOString(),
      interruptible: input.interruptible ?? true,
      resumeAllowed: input.resumeAllowed ?? true,
      brightnessOverride: input.brightnessOverride,
      payload: input.payload ?? {},
      hold: input.hold,
      previewLayout: input.previewLayout,
    };
  }

  private isExpired(event: DisplayEvent, now = this.clock()): boolean {
    return !event.hold && Date.parse(event.expiresAt) <= now.getTime();
  }

  private activate(event: DisplayEvent, result: EventResult = 'DISPLAYED') {
    this.current = event;
    this.started = this.clock().getTime();
    this.record(event, result);
  }

  private selectNext(now: Date) {
    while (this.queue.length) {
      const candidate = this.queue.shift()!;
      if (this.isExpired(candidate, now)) {
        this.remaining.delete(candidate.id);
        this.record(candidate, 'EXPIRED', 'Event verlopen voordat het getoond kon worden');
        continue;
      }
      this.activate(candidate, this.remaining.has(candidate.id) ? 'RESUMED' : 'DISPLAYED');
      return;
    }
    this.current = undefined;
  }

  receive(input: EventInput): { event?: DisplayEvent; result: EventResult; matchedRuleIds: string[] } {
    this.tick();
    const normalized = this.normalize(input);
    const existing = [this.current, ...this.queue].find(item => item?.id === normalized.id);
    if (existing) return { event: clone(existing), result: 'IGNORED', matchedRuleIds: [] };
    const evaluation = evaluateRules(normalized, this.rules, this.clock());
    if (!evaluation.event) {
      this.record(normalized, 'IGNORED', 'Rule heeft event genegeerd');
      return { result: 'IGNORED', matchedRuleIds: evaluation.matchedRuleIds };
    }
    const event = evaluation.event;
    const now = this.clock();
    if (this.isExpired(event, now)) {
      this.record(event, 'EXPIRED', 'Event was al verlopen');
      return { event, result: 'EXPIRED', matchedRuleIds: evaluation.matchedRuleIds };
    }
    if (!this.current) {
      this.activate(event);
      return { event, result: 'DISPLAYED', matchedRuleIds: evaluation.matchedRuleIds };
    }
    if (event.priority > this.current.priority && this.current.interruptible) {
      const previous = this.current;
      this.record(previous, 'INTERRUPTED', `Onderbroken door ${event.id}`);
      const left = this.timeLeft(previous, now);
      this.remaining.delete(previous.id);
      if (previous.resumeAllowed && (previous.hold || left > 0) && this.enqueue(previous)) {
        this.remaining.set(previous.id, left);
      }
      this.activate(event);
      return { event, result: 'DISPLAYED', matchedRuleIds: evaluation.matchedRuleIds };
    }
    const result = this.enqueue(event) ? 'QUEUED' : 'FAILED';
    return { event, result, matchedRuleIds: evaluation.matchedRuleIds };
  }

  private timeLeft(event: DisplayEvent, now: Date) {
    return (this.remaining.get(event.id) ?? event.duration * 1000) - (now.getTime() - this.started);
  }

  private enqueue(event: DisplayEvent) {
    if (this.queue.length >= this.maxQueue) {
      const lowest = this.queue[this.queue.length - 1];
      if (lowest.priority >= event.priority) {
        this.record(event, 'FAILED');
        return false;
      }
      this.queue.pop();
      this.remaining.delete(lowest.id);
      this.record(lowest, 'FAILED');
    }
    this.queue.push(event);
    this.queue.sort((a, b) => b.priority - a.priority);
    this.record(event, 'QUEUED');
    return true;
  }

  tick(now = this.clock()): void {
    this.queue = this.queue.filter(event => {
      if (!this.isExpired(event, now)) return true;
      this.remaining.delete(event.id);
      this.record(event, 'EXPIRED');
      return false;
    });
    if (this.current && !this.current.hold &&
        (this.isExpired(this.current, now) || this.timeLeft(this.current, now) <= 0)) {
      this.remaining.delete(this.current.id);
      this.record(this.current, 'EXPIRED');
      this.selectNext(now);
    }
  }

  clear(): void {
    if (this.current) this.record(this.current, 'IGNORED');
    this.queue.forEach(event => this.record(event, 'IGNORED'));
    this.current = undefined;
    this.queue = [];
    this.remaining.clear();
  }

  cancel(id: string): void {
    this.remaining.delete(id);
    if (this.current?.id === id) {
      this.record(this.current, 'IGNORED');
      this.selectNext(this.clock());
      return;
    }
    const index = this.queue.findIndex(event => event.id === id);
    if (index >= 0) this.record(this.queue.splice(index, 1)[0], 'IGNORED');
  }

  skip(): void {
    if (this.current) this.cancel(this.current.id);
  }

  snapshot(): EventEngineSnapshot {
    return clone({ current: this.current, queue: this.queue, history: this.history, suspended: [] });
  }

  get currentEvent(): DisplayEvent | undefined { return this.current ? clone(this.current) : undefined; }
  get queueLength(): number { return this.queue.length; }
  get eventHistory(): EventHistoryEntry[] { return clone(this.history); }
}
