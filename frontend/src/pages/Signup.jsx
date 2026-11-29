import { useState } from 'react'
import { useNavigate, Link } from 'react-router-dom'
import api from '../api'
import './Login.css'

export default function Signup() {
  const [form, setForm] = useState({
    username: '', password: '', confirm: '',
    name: '', age: '', gender: 'Male'
  })
  const [error, setError]     = useState('')
  const [loading, setLoading] = useState(false)
  const navigate = useNavigate()

  const set = k => e => setForm(f => ({ ...f, [k]: e.target.value }))

  const submit = async e => {
    e.preventDefault()
    setError('')
    if (form.password !== form.confirm) return setError('Passwords do not match')
    if (form.password.length < 12) return setError('Password must be at least 12 characters')
    setLoading(true)
    try {
      const { data } = await api.post('/api/signup', {
        username: form.username, password: form.password
      })
      await api.put(`/api/profile/${data.patient_id}`,
        { name: form.name || form.username, age: parseInt(form.age) || null, gender: form.gender },
        { headers: { Authorization: `Bearer ${data.access_token}` } }
      )
      localStorage.setItem('user', JSON.stringify({
        token: data.access_token, role: data.role,
        name: form.name || form.username, patient_id: data.patient_id
      }))
      navigate(data.role === 'doctor' ? '/doctor' : '/patient')
    } catch (err) {
      setError(err.response?.data?.detail || 'Signup failed')
    } finally {
      setLoading(false)
    }
  }

  return (
    <div className="login-bg">
      <div className="login-card" style={{ maxWidth: 500 }}>
        <Link to="/" style={{ textDecoration: 'none', display: 'inline-flex', alignItems: 'center', gap: 6, color: 'var(--text-muted)', fontSize: 12.5, fontWeight: 500, marginBottom: 16 }}>
          ← Back to Overview
        </Link>
        <Link to="/" className="login-brand" style={{ textDecoration: 'none' }}>
          <div className="login-brand-icon">🫀</div>
          <div>
            <div className="login-brand-name">PulseNet</div>
            <div className="login-brand-sub">Every Pulse Matters · Clinical Telemetry</div>
          </div>
        </Link>

        <h2>Create a Patient Account</h2>
        <p>Patient accounts can be created here. Clinician accounts are provisioned by an administrator.</p>

        <form onSubmit={submit}>
          <div style={{ display: 'grid', gridTemplateColumns: '1fr 1fr', gap: 12 }}>
            <div className="form-group">
              <label>Full Name</label>
              <input placeholder="e.g. Rahul Mehta" value={form.name} onChange={set('name')} />
            </div>
            <div className="form-group">
              <label>Age</label>
              <input type="number" placeholder="Age" value={form.age} min={1} max={120} onChange={set('age')} />
            </div>
          </div>

          <div style={{ display: 'grid', gridTemplateColumns: '1fr 1fr', gap: 12 }}>
            <div className="form-group">
              <label>Gender</label>
              <select value={form.gender} onChange={set('gender')} style={{
                width: '100%', padding: '11px 14px', background: '#ffffff',
                border: '1px solid var(--border-default)', borderRadius: 'var(--radius-sm)',
                color: 'var(--text-primary)', fontSize: 13.5, boxShadow: 'var(--shadow-xs)'
              }}>
                <option>Male</option><option>Female</option><option>Other</option>
              </select>
            </div>
            <div className="form-group">
              <label>Username</label>
              <input placeholder="Choose username" value={form.username} onChange={set('username')} required />
            </div>
          </div>

          <div style={{ display: 'grid', gridTemplateColumns: '1fr 1fr', gap: 12 }}>
            <div className="form-group">
              <label>Password</label>
              <input type="password" placeholder="At least 12 characters" value={form.password} onChange={set('password')} minLength={12} required />
            </div>
            <div className="form-group">
              <label>Confirm Password</label>
              <input type="password" placeholder="Repeat password" value={form.confirm} onChange={set('confirm')} minLength={12} required />
            </div>
          </div>

          {error && <p className="error-msg">{error}</p>}
          <button className="login-btn" type="submit" disabled={loading}>
            {loading ? 'Creating account...' : 'Create Patient Account'}
          </button>
        </form>

        <p style={{ textAlign: 'center', marginTop: 20, color: 'var(--text-muted)', fontSize: 13 }}>
          Already have an account?{' '}
          <Link to="/login" style={{ color: 'var(--primary)', fontWeight: 600, textDecoration: 'none' }}>
            Sign in
          </Link>
        </p>
      </div>
    </div>
  )
}
