import { useCallback, useEffect, useState } from 'react'
import api from '../api'

const MILESTONE_COLORS = {
  completed:   { bg: 'var(--success-light)', text: 'var(--success)', border: '#bbf7d0', label: 'Completed' },
  in_progress: { bg: 'var(--warning-light)', text: 'var(--warning)', border: '#fed7aa', label: 'In Progress' },
  pending:     { bg: 'var(--bg-canvas)', text: 'var(--text-secondary)', border: 'var(--border-default)', label: 'Pending' }
}

const createInitialForm = () => ({
  procedure_name: '',
  procedure_date: new Date().toISOString().slice(0, 10),
  diagnosis: '',
  indication: '',
  admission_date: '',
  discharge_date: '',
  hospital_name: '',
  discharge_summary: '',
  doctor_instructions: '',
})

export default function SurgeryHistory({
  patientId,
  patientName = '',
  isDoctor = false,
  startInCreateMode = false,
  onCloseCreate,
  onSurgeryRecorded,
  onBackToPatient,
}) {
  const [history, setHistory] = useState([])
  const [loading, setLoading] = useState(true)
  const [fetchError, setFetchError] = useState('')
  const [showForm, setShowForm] = useState(Boolean(startInCreateMode))
  const [form, setForm] = useState(createInitialForm)
  const [formError, setFormError] = useState('')
  const [successMsg, setSuccessMsg] = useState('')
  const [submitting, setSubmitting] = useState(false)

  useEffect(() => {
    setShowForm(Boolean(startInCreateMode))
    setFormError('')
  }, [startInCreateMode, patientId])

  const fetchHistory = useCallback(() => {
    if (!patientId) return
    setLoading(true)
    setFetchError('')
    api.get(`/api/recovery/${patientId}/history`)
      .then(r => setHistory(Array.isArray(r.data) ? r.data : []))
      .catch(err => {
        setFetchError(err.response?.data?.detail || 'Unable to load surgery history.')
      })
      .finally(() => setLoading(false))
  }, [patientId])

  useEffect(() => {
    fetchHistory()
  }, [fetchHistory])

  const openCreateForm = () => {
    setForm(createInitialForm())
    setFormError('')
    setSuccessMsg('')
    setShowForm(true)
  }

  const closeCreateForm = () => {
    setFormError('')
    setShowForm(false)
    onCloseCreate?.()
  }

  const handleSubmit = async (e) => {
    e.preventDefault()
    setFormError('')
    setSuccessMsg('')

    const procedureName = form.procedure_name.trim()
    const indication = form.indication.trim()
    const procedureDate = form.procedure_date.trim()
    const admissionDate = form.admission_date.trim()
    const dischargeDate = form.discharge_date.trim()

    if (!procedureName) {
      setFormError('Procedure name is required.')
      return
    }
    if (!procedureDate) {
      setFormError('Procedure date is required.')
      return
    }
    if (!indication) {
      setFormError('Surgical indication is required.')
      return
    }
    if (admissionDate && dischargeDate && dischargeDate < admissionDate) {
      setFormError('Discharge date cannot be earlier than admission date.')
      return
    }

    setSubmitting(true)
    try {
      const payload = {
        procedure_name: procedureName,
        procedure_date: procedureDate,
        diagnosis: form.diagnosis.trim() || null,
        indication,
        admission_date: admissionDate || null,
        discharge_date: dischargeDate || null,
        hospital_name: form.hospital_name.trim() || null,
        discharge_summary: form.discharge_summary.trim() || null,
        doctor_instructions: form.doctor_instructions.trim() || null,
      }
      const res = await api.post(`/api/recovery/${patientId}/history`, payload)
      setShowForm(false)
      setForm(createInitialForm())
      setSuccessMsg('Surgery record saved to patient history.')
      onCloseCreate?.()
      fetchHistory()
      onSurgeryRecorded?.(res.data)
    } catch (err) {
      setFormError(err.response?.data?.detail || 'Failed to save surgery record. Please try again.')
    } finally {
      setSubmitting(false)
    }
  }

  const toggleMilestone = async (historyId, index, curStatus) => {
    if (!isDoctor) return
    const nextStatus = curStatus === 'completed' ? 'in_progress' : 'completed'
    try {
      await api.put(`/api/recovery/history/${historyId}/milestone`, {
        milestone_index: index,
        status: nextStatus
      })
      fetchHistory()
    } catch (err) {
      setFetchError(err.response?.data?.detail || 'Failed to update milestone')
    }
  }

  return (
    <div className="saas-card" style={{ padding: 22, marginBottom: 22 }}>
      {/* Header */}
      <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between', gap: 12, marginBottom: 18, flexWrap: 'wrap' }}>
        <div style={{ display: 'flex', alignItems: 'center', gap: 10 }}>
          <div style={{ width: 36, height: 36, borderRadius: 8, background: 'var(--primary-light)', display: 'flex', alignItems: 'center', justifyContent: 'center', fontSize: 18 }}>
            📜
          </div>
          <div>
            <h3 style={{ fontSize: 16, fontWeight: 700, color: 'var(--text-primary)', margin: 0 }}>
              Patient Surgery & Major Treatment History
            </h3>
            <p style={{ color: 'var(--text-secondary)', fontSize: 12, margin: '2px 0 0 0' }}>
              {patientName ? `${patientName} · ` : ''}Verified chronological surgical procedures, hospitalizations, recovery milestones, and post-op instructions
            </p>
          </div>
        </div>

        <div style={{ display: 'flex', gap: 8, alignItems: 'center', flexWrap: 'wrap' }}>
          {onBackToPatient && (
            <button
              type="button"
              onClick={onBackToPatient}
              className="saas-btn saas-btn-secondary"
              style={{ padding: '7px 14px', fontSize: 12 }}
            >
              ← Return to Patient Record
            </button>
          )}
          {isDoctor && !showForm && (
            <button
              type="button"
              onClick={openCreateForm}
              className="saas-btn saas-btn-primary"
              style={{ padding: '7px 14px', fontSize: 12 }}
            >
              + Record Surgery
            </button>
          )}
        </div>
      </div>

      {successMsg && (
        <div style={{
          padding: '10px 14px', marginBottom: 16, borderRadius: 8,
          background: 'var(--success-light)', border: '1px solid #bbf7d0',
          color: 'var(--success)', fontSize: 13, fontWeight: 600,
          display: 'flex', justifyContent: 'space-between', alignItems: 'center'
        }}>
          <span>✓ {successMsg}</span>
          <button type="button" onClick={() => setSuccessMsg('')} style={{ background: 'transparent', border: 'none', color: 'var(--success)', cursor: 'pointer', fontWeight: 700 }}>✕</button>
        </div>
      )}

      {/* Record Surgery Form (Doctor Only) */}
      {isDoctor && showForm && (
        <form onSubmit={handleSubmit} style={{
          background: 'var(--bg-canvas)', border: '1px solid var(--border-default)',
          borderRadius: 12, padding: 20, marginBottom: 22
        }}>
          <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', marginBottom: 16, flexWrap: 'wrap', gap: 8 }}>
            <div>
              <h4 style={{ margin: 0, fontSize: 15, fontWeight: 700, color: 'var(--text-primary)' }}>
                Record New Surgery {patientName ? `for ${patientName}` : ''}
              </h4>
              <p style={{ margin: '2px 0 0 0', fontSize: 12, color: 'var(--text-secondary)' }}>
                Saves directly to the patient&apos;s surgical history and enables post-operative recovery tracking.
              </p>
            </div>
            <button
              type="button"
              onClick={closeCreateForm}
              className="saas-btn saas-btn-secondary"
              style={{ padding: '6px 12px', fontSize: 12 }}
            >
              ← Cancel & Return
            </button>
          </div>

          {formError && (
            <div role="alert" style={{
              padding: '10px 14px', marginBottom: 14, borderRadius: 8,
              background: 'var(--danger-light)', border: '1px solid #fecaca',
              color: 'var(--danger)', fontSize: 13, fontWeight: 600
            }}>
              ⚠️ {formError}
            </div>
          )}

          <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fit, minmax(220px, 1fr))', gap: 14, marginBottom: 14 }}>
            <div>
              <label htmlFor="surgery-procedure-name" style={{ display: 'block', fontSize: 12, fontWeight: 600, color: 'var(--text-primary)', marginBottom: 5 }}>
                Procedure Name *
              </label>
              <input
                id="surgery-procedure-name"
                type="text"
                placeholder="e.g. Laparoscopic Cholecystectomy"
                value={form.procedure_name}
                onChange={e => setForm(f => ({ ...f, procedure_name: e.target.value }))}
                required
                style={{ width: '100%', padding: '9px 12px', borderRadius: 8, border: '1px solid var(--border-default)', background: '#fff', fontSize: 13, boxSizing: 'border-box' }}
              />
            </div>

            <div>
              <label htmlFor="surgery-procedure-date" style={{ display: 'block', fontSize: 12, fontWeight: 600, color: 'var(--text-primary)', marginBottom: 5 }}>
                Surgery Date *
              </label>
              <input
                id="surgery-procedure-date"
                type="date"
                value={form.procedure_date}
                onChange={e => setForm(f => ({ ...f, procedure_date: e.target.value }))}
                required
                style={{ width: '100%', padding: '9px 12px', borderRadius: 8, border: '1px solid var(--border-default)', background: '#fff', fontSize: 13, boxSizing: 'border-box' }}
              />
            </div>

            <div>
              <label htmlFor="surgery-diagnosis" style={{ display: 'block', fontSize: 12, fontWeight: 600, color: 'var(--text-primary)', marginBottom: 5 }}>
                Diagnosis
              </label>
              <input
                id="surgery-diagnosis"
                type="text"
                placeholder="e.g. Acute Cholecystitis"
                value={form.diagnosis}
                onChange={e => setForm(f => ({ ...f, diagnosis: e.target.value }))}
                style={{ width: '100%', padding: '9px 12px', borderRadius: 8, border: '1px solid var(--border-default)', background: '#fff', fontSize: 13, boxSizing: 'border-box' }}
              />
            </div>

            <div>
              <label htmlFor="surgery-indication" style={{ display: 'block', fontSize: 12, fontWeight: 600, color: 'var(--text-primary)', marginBottom: 5 }}>
                Indication *
              </label>
              <input
                id="surgery-indication"
                type="text"
                placeholder="e.g. Symptomatic Cholelithiasis"
                value={form.indication}
                onChange={e => setForm(f => ({ ...f, indication: e.target.value }))}
                required
                style={{ width: '100%', padding: '9px 12px', borderRadius: 8, border: '1px solid var(--border-default)', background: '#fff', fontSize: 13, boxSizing: 'border-box' }}
              />
            </div>

            <div>
              <label htmlFor="surgery-admission-date" style={{ display: 'block', fontSize: 12, fontWeight: 600, color: 'var(--text-primary)', marginBottom: 5 }}>
                Admission Date
              </label>
              <input
                id="surgery-admission-date"
                type="date"
                value={form.admission_date}
                onChange={e => setForm(f => ({ ...f, admission_date: e.target.value }))}
                style={{ width: '100%', padding: '9px 12px', borderRadius: 8, border: '1px solid var(--border-default)', background: '#fff', fontSize: 13, boxSizing: 'border-box' }}
              />
            </div>

            <div>
              <label htmlFor="surgery-discharge-date" style={{ display: 'block', fontSize: 12, fontWeight: 600, color: 'var(--text-primary)', marginBottom: 5 }}>
                Discharge Date
              </label>
              <input
                id="surgery-discharge-date"
                type="date"
                value={form.discharge_date}
                onChange={e => setForm(f => ({ ...f, discharge_date: e.target.value }))}
                style={{ width: '100%', padding: '9px 12px', borderRadius: 8, border: '1px solid var(--border-default)', background: '#fff', fontSize: 13, boxSizing: 'border-box' }}
              />
            </div>

            <div>
              <label htmlFor="surgery-hospital-name" style={{ display: 'block', fontSize: 12, fontWeight: 600, color: 'var(--text-primary)', marginBottom: 5 }}>
                Hospital / Facility
              </label>
              <input
                id="surgery-hospital-name"
                type="text"
                placeholder="e.g. Apollo Multispecialty Hospital"
                value={form.hospital_name}
                onChange={e => setForm(f => ({ ...f, hospital_name: e.target.value }))}
                style={{ width: '100%', padding: '9px 12px', borderRadius: 8, border: '1px solid var(--border-default)', background: '#fff', fontSize: 13, boxSizing: 'border-box' }}
              />
            </div>
          </div>

          <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fit, minmax(260px, 1fr))', gap: 14, marginBottom: 16 }}>
            <div>
              <label htmlFor="surgery-discharge-summary" style={{ display: 'block', fontSize: 12, fontWeight: 600, color: 'var(--text-primary)', marginBottom: 5 }}>
                Discharge Summary
              </label>
              <textarea
                id="surgery-discharge-summary"
                rows={3}
                placeholder="Operative notes and hospital course..."
                value={form.discharge_summary}
                onChange={e => setForm(f => ({ ...f, discharge_summary: e.target.value }))}
                style={{ width: '100%', padding: '9px 12px', borderRadius: 8, border: '1px solid var(--border-default)', background: '#fff', fontSize: 13, boxSizing: 'border-box', resize: 'vertical' }}
              />
            </div>

            <div>
              <label htmlFor="surgery-doctor-instructions" style={{ display: 'block', fontSize: 12, fontWeight: 600, color: 'var(--text-primary)', marginBottom: 5 }}>
                Post-Op Recovery Instructions
              </label>
              <textarea
                id="surgery-doctor-instructions"
                rows={3}
                placeholder="Wound care, activity restrictions, warning signs..."
                value={form.doctor_instructions}
                onChange={e => setForm(f => ({ ...f, doctor_instructions: e.target.value }))}
                style={{ width: '100%', padding: '9px 12px', borderRadius: 8, border: '1px solid var(--border-default)', background: '#fff', fontSize: 13, boxSizing: 'border-box', resize: 'vertical' }}
              />
            </div>
          </div>

          <div style={{ display: 'flex', gap: 10, justifyContent: 'flex-end', flexWrap: 'wrap' }}>
            <button
              type="button"
              onClick={closeCreateForm}
              className="saas-btn saas-btn-secondary"
              style={{ padding: '8px 16px', fontSize: 13 }}
            >
              Cancel
            </button>
            <button
              type="submit"
              disabled={submitting}
              className="saas-btn saas-btn-primary"
              style={{ padding: '8px 18px', fontSize: 13 }}
            >
              {submitting ? 'Saving Surgery Record...' : 'Save Surgery Record'}
            </button>
          </div>
        </form>
      )}

      {fetchError && (
        <div role="alert" style={{
          padding: '12px 16px', marginBottom: 16, borderRadius: 8,
          background: 'var(--danger-light)', border: '1px solid #fecaca',
          color: 'var(--danger)', fontSize: 13, display: 'flex', justifyContent: 'space-between', alignItems: 'center', gap: 10
        }}>
          <span>⚠️ {fetchError}</span>
          <button type="button" onClick={fetchHistory} className="saas-btn saas-btn-secondary" style={{ padding: '5px 12px', fontSize: 12 }}>
            Retry
          </button>
        </div>
      )}

      {loading ? (
        <div style={{ color: 'var(--text-secondary)', fontSize: 13, padding: 12 }}>Loading medical history...</div>
      ) : history.length === 0 ? (
        <div style={{ padding: 24, textAlign: 'center', color: 'var(--text-secondary)', fontSize: 13, background: 'var(--bg-canvas)', borderRadius: 10, border: '1px dashed var(--border-default)' }}>
          <div style={{ marginBottom: isDoctor && !showForm ? 12 : 0 }}>
            No surgical or major treatment records documented for this patient yet.
          </div>
          {isDoctor && !showForm && (
            <button
              type="button"
              onClick={openCreateForm}
              className="saas-btn saas-btn-primary"
              style={{ padding: '8px 16px', fontSize: 12.5 }}
            >
              + Record First Surgery
            </button>
          )}
        </div>
      ) : (
        <div style={{ display: 'flex', flexDirection: 'column', gap: 20 }}>
          {history.map(record => {
            const milestones = record.recovery_milestones || []
            const followups = record.followup_appointments || []

            return (
              <div key={record.id} style={{
                background: 'var(--bg-surface)', border: '1px solid var(--border-default)', borderRadius: 12, padding: 20,
                boxShadow: 'var(--shadow-xs)'
              }}>
                {/* Title & Date */}
                <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'flex-start', marginBottom: 14, flexWrap: 'wrap', gap: 8 }}>
                  <div>
                    <h4 style={{ fontSize: 16, fontWeight: 700, color: 'var(--primary)', margin: '0 0 4px 0' }}>
                      {record.procedure_name}
                    </h4>
                    {record.diagnosis && (
                      <div style={{ fontSize: 12.5, color: 'var(--text-primary)', marginBottom: 2 }}>
                        <strong>Diagnosis:</strong> {record.diagnosis}
                      </div>
                    )}
                    <div style={{ fontSize: 12, color: 'var(--text-secondary)' }}>
                      <strong style={{ color: 'var(--text-primary)' }}>Indication:</strong> {record.indication}
                    </div>
                  </div>
                  <div style={{ textAlign: 'right' }}>
                    <div style={{ fontSize: 12, fontWeight: 600, color: 'var(--text-primary)' }}>
                      Date: {record.procedure_date}
                    </div>
                    <div style={{ fontSize: 11, color: 'var(--text-secondary)' }}>
                      {record.hospital_name || 'Hospital record'}
                    </div>
                  </div>
                </div>

                {/* Admission & Discharge Dates */}
                {(record.admission_date || record.discharge_date) && (
                  <div style={{ display: 'flex', gap: 16, marginBottom: 14, fontSize: 12, background: 'var(--bg-canvas)', border: '1px solid var(--border-default)', padding: '8px 12px', borderRadius: 8, flexWrap: 'wrap' }}>
                    {record.admission_date && <span>🏥 <strong style={{ color: 'var(--text-primary)' }}>Admission:</strong> {record.admission_date}</span>}
                    {record.discharge_date && <span>🏠 <strong style={{ color: 'var(--text-primary)' }}>Discharge:</strong> {record.discharge_date}</span>}
                  </div>
                )}

                {/* Discharge Summary */}
                {record.discharge_summary && (
                  <div style={{ marginBottom: 14 }}>
                    <div style={{ fontSize: 11, fontWeight: 700, textTransform: 'uppercase', color: 'var(--text-secondary)', marginBottom: 4 }}>
                      Discharge Summary
                    </div>
                    <div style={{ fontSize: 13, color: 'var(--text-secondary)', lineHeight: 1.55, background: 'var(--bg-canvas)', padding: '10px 14px', borderRadius: 8, border: '1px solid var(--border-default)' }}>
                      {record.discharge_summary}
                    </div>
                  </div>
                )}

                {/* Doctor Instructions */}
                {record.doctor_instructions && (
                  <div style={{ marginBottom: 14 }}>
                    <div style={{ fontSize: 11, fontWeight: 700, textTransform: 'uppercase', color: 'var(--primary)', marginBottom: 4 }}>
                      Prescribed Home Recovery Instructions
                    </div>
                    <div style={{ fontSize: 12.5, color: '#1e40af', lineHeight: 1.55, background: 'var(--primary-light)', padding: '10px 14px', borderRadius: 8, borderLeft: '4px solid var(--primary)', border: '1px solid #bfdbfe' }}>
                      {record.doctor_instructions}
                    </div>
                  </div>
                )}

                {/* Medication changes */}
                {record.medication_changes && (
                  <div style={{ marginBottom: 14, fontSize: 12, color: 'var(--warning)', background: 'var(--warning-light)', padding: '8px 12px', borderRadius: 8, border: '1px solid #fed7aa' }}>
                    <strong>Regimen Adjustments:</strong> {record.medication_changes}
                  </div>
                )}

                {/* Recovery Milestones */}
                {milestones.length > 0 && (
                  <div style={{ marginTop: 16 }}>
                    <div style={{ fontSize: 12, fontWeight: 700, textTransform: 'uppercase', color: 'var(--text-secondary)', marginBottom: 8 }}>
                      Recovery Milestones Tracker {isDoctor && <span style={{ fontSize: 11, color: 'var(--primary)', textTransform: 'none', fontWeight: 600 }}>(Click to update status)</span>}
                    </div>
                    <div style={{ display: 'flex', flexDirection: 'column', gap: 6 }}>
                      {milestones.map((m, idx) => {
                        const mStyle = MILESTONE_COLORS[m.status] || MILESTONE_COLORS.pending
                        return (
                          <div
                            key={idx}
                            onClick={() => toggleMilestone(record.id, idx, m.status)}
                            style={{
                              display: 'flex', justifyContent: 'space-between', alignItems: 'center',
                              padding: '9px 14px', background: 'var(--bg-canvas)', borderRadius: 8,
                              border: `1px solid ${mStyle.border}`,
                              cursor: isDoctor ? 'pointer' : 'default', transition: 'all 0.15s'
                            }}
                            onMouseOver={e => { if (isDoctor) e.currentTarget.style.borderColor = 'var(--primary)' }}
                            onMouseOut={e => { if (isDoctor) e.currentTarget.style.borderColor = mStyle.border }}
                          >
                            <span style={{ fontSize: 12.5, fontWeight: 500, color: 'var(--text-primary)' }}>
                              Day {m.day}: {m.milestone}
                            </span>
                            <span style={{
                              fontSize: 10, fontWeight: 700, textTransform: 'uppercase',
                              padding: '2px 8px', borderRadius: 10, background: mStyle.bg, color: mStyle.text,
                              border: `1px solid ${mStyle.border}`
                            }}>
                              {mStyle.label}
                            </span>
                          </div>
                        )
                      })}
                    </div>
                  </div>
                )}

                {/* Follow-up appointments */}
                {followups.length > 0 && (
                  <div style={{ marginTop: 16 }}>
                    <div style={{ fontSize: 12, fontWeight: 700, textTransform: 'uppercase', color: 'var(--text-secondary)', marginBottom: 8 }}>
                      Follow-up Consultations
                    </div>
                    <div style={{ display: 'flex', gap: 10, flexWrap: 'wrap' }}>
                      {followups.map((f, idx) => (
                        <div key={idx} style={{
                          background: 'var(--bg-canvas)', border: '1px solid var(--border-default)', borderRadius: 8,
                          padding: '10px 14px', fontSize: 12, flex: 1, minWidth: 200,
                          boxShadow: 'var(--shadow-xs)'
                        }}>
                          <div style={{ fontWeight: 600, color: 'var(--text-primary)' }}>📅 {f.date}</div>
                          <div style={{ color: 'var(--text-secondary)', fontSize: 11, marginTop: 2 }}>{f.purpose}</div>
                          <div style={{ color: 'var(--text-light)', fontSize: 11, marginTop: 2 }}>{f.doctor} • {f.clinic}</div>
                        </div>
                      ))}
                    </div>
                  </div>
                )}
              </div>
            )
          })}
        </div>
      )}
    </div>
  )
}
