import unittest

from pydantic import ValidationError

from models import SurgeryRegistration


class SurgeryRegistrationTests(unittest.TestCase):
    def test_accepts_complete_surgery_registration(self):
        registration = SurgeryRegistration(
            procedure_name="Laparoscopic Cholecystectomy",
            procedure_date="2026-11-29",
            primary_diagnosis="Symptomatic gallstones",
            indication="Recurrent biliary colic",
            admission_date="2026-11-28",
            discharge_date="2026-11-30",
        )
        self.assertEqual(str(registration.procedure_date), "2026-11-29")

    def test_rejects_discharge_before_procedure(self):
        with self.assertRaises(ValidationError):
            SurgeryRegistration(
                procedure_name="Appendectomy",
                procedure_date="2026-11-29",
                primary_diagnosis="Acute appendicitis",
                indication="Severe right lower quadrant pain",
                discharge_date="2026-11-28",
            )

    def test_rejects_missing_required_clinical_fields(self):
        with self.assertRaises(ValidationError):
            SurgeryRegistration(
                procedure_name="",
                procedure_date="2026-11-29",
                primary_diagnosis="",
                indication="",
            )


if __name__ == "__main__":
    unittest.main()
