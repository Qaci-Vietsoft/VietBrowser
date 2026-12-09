// The mock server of this document (one per page load in the mock build).
import type { MockServer } from './server';

let current: MockServer | null = null;

export function setCurrentServer(server: MockServer): void {
  current = server;
}

export function currentServer(): MockServer {
  if (!current) throw new Error('mock server not connected');
  return current;
}
