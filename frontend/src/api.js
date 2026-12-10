import axios from 'axios'

export function getApiBaseUrl() {
  const configured = import.meta.env.VITE_API_URL?.trim()
  if (configured) {
    return configured.replace(/\/+$/, '')
  }
  if (typeof window !== 'undefined') {
    const { hostname, origin } = window.location
    if (hostname === 'localhost' || hostname === '127.0.0.1') {
      return `http://${hostname}:8001`
    }
    return origin
  }
  return 'http://localhost:8001'
}

export function getWsBaseUrl() {
  const apiBase = getApiBaseUrl()
  return apiBase.replace(/^https:/i, 'wss:').replace(/^http:/i, 'ws:')
}

const api = axios.create({ baseURL: getApiBaseUrl() })

api.interceptors.request.use(cfg => {
  const user = JSON.parse(localStorage.getItem('user') || 'null')
  if (user?.token) cfg.headers.Authorization = `Bearer ${user.token}`
  return cfg
})

export default api
