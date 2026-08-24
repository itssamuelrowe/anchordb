import { useEffect, useState } from "react";
import Box from "@mui/material/Box";
import Typography from "@mui/material/Typography";
import Tooltip from "@mui/material/Tooltip";
import AnchorIcon from "@mui/icons-material/AnchorRounded";
import TableRowsIcon from "@mui/icons-material/TableRowsRounded";
import TerminalIcon from "@mui/icons-material/TerminalRounded";
import BarChartIcon from "@mui/icons-material/BarChartRounded";
import BrowserPage from "./pages/BrowserPage";
import ConsolePage from "./pages/ConsolePage";
import StatsPage   from "./pages/StatsPage";
import { client } from "./api";

type Tab = "documents" | "shell" | "stats";

const TABS: { id: Tab; label: string; icon: React.ReactNode }[] = [
  { id: "documents", label: "Documents", icon: <TableRowsIcon sx={{ fontSize: 14 }} /> },
  { id: "shell",     label: "Shell",     icon: <TerminalIcon  sx={{ fontSize: 14 }} /> },
  { id: "stats",     label: "Stats",     icon: <BarChartIcon  sx={{ fontSize: 14 }} /> },
];

export default function App() {
  const [tab,     setTab]     = useState<Tab>("documents");
  const [healthy, setHealthy] = useState<boolean | null>(null);

  useEffect(() => {
    const check = () =>
      client.health().then(() => setHealthy(true)).catch(() => setHealthy(false));
    check();
    const t = setInterval(check, 10_000);
    return () => clearInterval(t);
  }, []);

  return (
    <Box sx={{ display: "flex", flexDirection: "column", height: "100%", bgcolor: "#0D1117" }}>
      {/* Topbar */}
      <Box sx={{
        display: "flex", alignItems: "center",
        px: 2, height: 44, flexShrink: 0,
        borderBottom: "1px solid #21262D",
        bgcolor: "#161B22",
      }}>
        {/* Brand */}
        <Box sx={{ display: "flex", alignItems: "center", gap: 1, mr: 3, flexShrink: 0 }}>
          <AnchorIcon sx={{ color: "#4ADE80", fontSize: 17 }} />
          <Typography sx={{ fontSize: "0.875rem", fontWeight: 700, color: "#E6EDF3", letterSpacing: "-0.01em" }}>
            AnchorDB
          </Typography>
        </Box>

        {/* Tabs */}
        <Box sx={{ display: "flex", height: "100%", gap: 0 }}>
          {TABS.map(({ id, label, icon }) => (
            <Box
              key={id}
              onClick={() => setTab(id)}
              sx={{
                display: "flex", alignItems: "center", gap: 0.75,
                px: 1.75, height: "100%", cursor: "pointer",
                borderBottom: "2px solid",
                borderColor: tab === id ? "#4ADE80" : "transparent",
                color: tab === id ? "#E6EDF3" : "#8B949E",
                fontSize: "0.8125rem",
                fontWeight: tab === id ? 600 : 400,
                transition: "color 0.15s, border-color 0.15s",
                "&:hover": { color: "#C9D1D9" },
                userSelect: "none",
              }}
            >
              {icon}
              {label}
            </Box>
          ))}
        </Box>

        <Box sx={{ flex: 1 }} />

        {/* Connection pill */}
        <Tooltip title={
          healthy === true  ? "Server reachable" :
          healthy === false ? "Cannot reach server" : "Checking…"
        }>
          <Box sx={{ display: "flex", alignItems: "center", gap: 0.75, cursor: "default" }}>
            <Box sx={{
              width: 7, height: 7, borderRadius: "50%",
              bgcolor: healthy === true ? "#3FB950" : healthy === false ? "#F85149" : "#484F58",
              boxShadow: healthy === true ? "0 0 6px rgba(63,185,80,0.6)" : "none",
              transition: "background-color 0.3s",
            }} />
            <Typography sx={{ fontSize: "0.75rem", color: "#8B949E" }}>
              {healthy === true ? "Connected" : healthy === false ? "Offline" : "…"}
            </Typography>
          </Box>
        </Tooltip>
      </Box>

      {/* Page — keep all mounted so state is preserved when switching tabs */}
      <Box sx={{ flex: 1, overflow: "hidden", display: "flex", position: "relative" }}>
        <Box sx={{ display: tab === "documents" ? "flex" : "none", flex: 1, overflow: "hidden" }}>
          <BrowserPage />
        </Box>
        <Box sx={{ display: tab === "shell" ? "flex" : "none", flex: 1, overflow: "hidden" }}>
          <ConsolePage />
        </Box>
        <Box sx={{ display: tab === "stats" ? "flex" : "none", flex: 1, overflow: "hidden" }}>
          <StatsPage />
        </Box>
      </Box>
    </Box>
  );
}
