import axios from "axios";

const BASE_URL = import.meta.env.VITE_API_URL ?? "http://localhost:7700";

export const api = axios.create({ baseURL: BASE_URL });

export type Doc = Record<string, unknown> & { _id: string };

export interface SstSegmentInfo {
  file:        string;
  bytes:       number;
  entries?:    number;
  tombstones?: number;
  createdAt?:  number;
  version?:    string;
}

export interface StatsResponse {
  dataDir:       string;
  walBytes:      number;
  sstBytes:      number;
  totalBytes:    number;
  segmentCount:  number;
  segments:      SstSegmentInfo[];
  queryLogCount: number;
}

export interface QueryRequest {
  filter?: Record<string, unknown>;
  pipeline?: unknown[];
}

export interface DeleteManyRequest {
  filter: Record<string, unknown>;
}

export interface HistoryEntry {
  _id:    string;
  method: string;
  path:   string;
  status: number;
  ms:     number;
  body?:  Record<string, unknown>;
}

export const client = {
  health: () => api.get<{ status: string }>("/health"),

  insert: (doc: Doc) => api.post<{ ok: boolean; _id: string }>("/documents", doc),

  getById: (id: string) => api.get<Doc>(`/documents/${encodeURIComponent(id)}`),

  update: (id: string, spec: Record<string, unknown>) =>
    api.patch<Doc>(`/documents/${encodeURIComponent(id)}`, spec),

  deleteOne: (id: string) =>
    api.delete<{ ok: boolean; _id: string }>(`/documents/${encodeURIComponent(id)}`),

  query: (req: QueryRequest, noLog = false) => api.post<Doc[]>("/documents/query", noLog ? { ...req, noLog: true } : req),

  deleteMany: (req: DeleteManyRequest) =>
    api.delete<{ ok: boolean; deletedCount: number }>("/documents", { data: req }),

  compact: () => api.post<{ ok: boolean }>("/compact"),

  stats: () => api.get<StatsResponse>("/stats"),

  queryLog: (limit = 50) =>
    api.post<Doc[]>("/documents/query", {
      filter: { _id: { $gte: "qlog:", $lt: "qlog;" } },
      pipeline: [{ $sort: { field: "_id", ascending: false } }, { $limit: limit }],
    }),

  queryHistory: (limit = 100) =>
    api.get<HistoryEntry[]>(`/query-history?limit=${limit}`),
};
