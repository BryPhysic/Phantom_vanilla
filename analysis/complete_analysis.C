// ============================================================================
// complete_analysis.C — Analisis Completo: Longitudinal + Transversal + RAW
// ============================================================================
//
// DESCRIPCION:
//   Script principal de analisis. A partir de UN archivo ROOT calcula:
//     1. Distribucion longitudinal (Curva de Bragg)
//        - Dosis total, protones primarios y secundarios
//        - Posicion del pico, razon pico/entrada, conversion a Gray
//     2. Distribucion transversal (Perfiles Y y Z)
//        - A tres profundidades: entrada, mitad del rango, pico de Bragg
//        - FWHM y sigma en cada profundidad
//        - Mapa 2D Y-Z en el pico
//     3. Exportacion de datos crudos
//        - Tabla ASCII con columnas: profundidad, dosis, dosis_primaria, dosis_secundaria
//
// USO:
//   root -l 'complete_analysis.C("../build/output/raw_150MeV_200000evts_run0.root")'
//   root -l complete_analysis.C          <- usa archivo por defecto
//
// SALIDAS:
//   complete_longitudinal_[E]MeV.png    — Curva de Bragg completa
//   complete_transverse_[E]MeV.png      — Perfiles transversales en 3 planos
//   raw_bragg_[E]MeV.txt                — Tabla ASCII con datos longitudinales
//   raw_transverse_[E]MeV.txt           — Tabla ASCII con perfil transversal en el pico
//
// ============================================================================

#include <TCanvas.h>
#include <TFile.h>
#include <TH1D.h>
#include <TH2D.h>
#include <TLatex.h>
#include <TLegend.h>
#include <TLine.h>
#include <TStyle.h>
#include <TTree.h>
#include <fstream>
#include <iostream>

// ----------------------------------------------------------------------------
// Funcion auxiliar: calcula FWHM y sigma de un histograma 1D
// Devuelve {fwhm, sigma, x_media}
// ----------------------------------------------------------------------------
struct BeamStats {
  double fwhm;
  double sigma;
  double mean;
};

BeamStats calcBeamStats(TH1D *h) {
  BeamStats s = {0., 0., 0.};
  if (!h || h->GetMaximum() <= 0)
    return s;

  double maxVal = h->GetMaximum();
  int binLeft = h->FindFirstBinAbove(maxVal / 2.0);
  int binRight = h->FindLastBinAbove(maxVal / 2.0);
  s.fwhm = h->GetBinCenter(binRight) - h->GetBinCenter(binLeft);

  // Calcular media y sigma ponderados por contenido
  double sumW = 0., sumWx = 0., sumWx2 = 0.;
  for (int b = 1; b <= h->GetNbinsX(); b++) {
    double x = h->GetBinCenter(b);
    double w = h->GetBinContent(b);
    sumW += w;
    sumWx += w * x;
    sumWx2 += w * x * x;
  }
  if (sumW > 0) {
    s.mean = sumWx / sumW;
    double var = sumWx2 / sumW - s.mean * s.mean;
    s.sigma = (var > 0) ? TMath::Sqrt(var) : 0.;
  }
  return s;
}

// ============================================================================
void complete_analysis(
    TString filename = "../build/output/raw_150MeV_200000evts_run0.root") {

  // --- Estilo global ---
  gStyle->SetOptStat(0);
  gStyle->SetPalette(kRainBow);
  gStyle->SetTitleFont(42, "XYT");
  gStyle->SetLabelFont(42, "XY");
  gStyle->SetFrameLineWidth(2);
  gStyle->SetPadGridX(kTRUE);
  gStyle->SetPadGridY(kTRUE);
  gStyle->SetPadLeftMargin(0.12);
  gStyle->SetPadBottomMargin(0.12);

  // =========================================================================
  // SECCION 0: Extraer metadatos del nombre del archivo
  // =========================================================================
  TString energyStr = filename;
  if (energyStr.Contains("raw_")) {
    energyStr = energyStr(energyStr.Index("raw_") + 4, 10);
    energyStr = energyStr(0, energyStr.Index("MeV"));
  }
  double energy = energyStr.Atof();

  TString evtStr = filename;
  if (evtStr.Contains("MeV_")) {
    evtStr = evtStr(evtStr.Index("MeV_") + 4, 20);
    evtStr = evtStr(0, evtStr.Index("evts"));
  }
  int nProtons = evtStr.Atoi();

  std::cout << "\n============================================================"
            << std::endl;
  std::cout << "   COMPLETE ANALYSIS — Phantom Hadron Therapy Simulation" << std::endl;
  std::cout << "============================================================"
            << std::endl;
  std::cout << " Archivo  : " << filename << std::endl;
  std::cout << " Energia  : " << energy << " MeV" << std::endl;
  std::cout << " Protones : " << nProtons << std::endl;

  // =========================================================================
  // SECCION 1: Abrir archivo ROOT
  // =========================================================================
  TFile *f = TFile::Open(filename);
  if (!f || f->IsZombie()) {
    std::cout << "ERROR: No se puede abrir el archivo: " << filename << std::endl;
    return;
  }
  TTree *tree = (TTree *)f->Get("raw_data");
  if (!tree) {
    std::cout << "ERROR: TTree 'raw_data' no encontrado en " << filename << std::endl;
    f->Close();
    return;
  }
  Long64_t totalSteps = tree->GetEntries();
  std::cout << " Steps totales en TTree: " << totalSteps << std::endl;

  // =========================================================================
  // SECCION 2: DISTRIBUCION LONGITUDINAL (Curva de Bragg)
  // =========================================================================
  std::cout << "\n--- [1/3] Distribución Longitudinal ---" << std::endl;

  // Parametros del phantom para conversion a Gray
  double phantom_dy = 20.0; // cm
  double phantom_dz = 20.0; // cm
  double rho = 1.0;         // g/cm^3 (agua)
  int nBins = 300;
  double xMin = -12.0, xMax = 22.0;
  double binWidth = (xMax - xMin) / nBins; // cm

  double volume_cm3 = binWidth * phantom_dy * phantom_dz; // cm^3 por bin
  double mass_kg = volume_cm3 * rho / 1000.0;             // kg por bin
  double MeV_to_Gy = 1.602e-13 / mass_kg;                 // factor de escala

  // Histogramas en MeV (unidades de simulacion)
  TH1D *hTotal = new TH1D("hTotal", "", nBins, xMin, xMax);
  TH1D *hPrimary = new TH1D("hPrimary", "", nBins, xMin, xMax);

  tree->Draw("x_pre>>hTotal",
             "edep*(volumeName==\"Phantom_phys\")", "goff");
  tree->Draw("x_pre>>hPrimary",
             "edep*(volumeName==\"Phantom_phys\" && particleName==\"proton\" && parentID==0)",
             "goff");

  TH1D *hSecondary = (TH1D *)hTotal->Clone("hSecondary");
  hSecondary->Add(hPrimary, -1.0);

  // Convertir a Gray
  TH1D *hTotalGy = (TH1D *)hTotal->Clone("hTotalGy");
  TH1D *hPrimaryGy = (TH1D *)hPrimary->Clone("hPrimaryGy");
  TH1D *hSecondaryGy = (TH1D *)hSecondary->Clone("hSecondaryGy");
  hTotalGy->Scale(MeV_to_Gy);
  hPrimaryGy->Scale(MeV_to_Gy);
  hSecondaryGy->Scale(MeV_to_Gy);

  // Suavizado minimo (preserva estadistica, solo quita ruido de bin a bin)
  hTotal->Smooth(2);
  hPrimary->Smooth(2);
  hSecondary->Smooth(2);
  hTotalGy->Smooth(2);
  hPrimaryGy->Smooth(2);
  hSecondaryGy->Smooth(2);

  // Encontrar pico en la region del phantom (evitar ruido antes de la entrada)
  hPrimaryGy->GetXaxis()->SetRangeUser(-5.0, xMax);
  int peakBin = hPrimaryGy->GetMaximumBin();
  double peakX = hPrimaryGy->GetBinCenter(peakBin);
  double peakDose = hPrimaryGy->GetBinContent(peakBin);
  hPrimaryGy->GetXaxis()->SetRangeUser(xMin, xMax);

  // Dosis en la entrada del phantom (~x = -10 cm, pero en la simulacion
  // la cara de entrada del phantom esta en x = -10 cm)
  int entryBin = hPrimaryGy->FindBin(-9.5);
  double entryDose = hPrimaryGy->GetBinContent(entryBin);
  double bpRatio = (entryDose > 0) ? peakDose / entryDose : 0.;

  // Energia total depositada
  double totalEdep_MeV = hTotal->Integral("width");
  double totalEdep_Gy = totalEdep_MeV * MeV_to_Gy;

  std::cout << " Posicion del pico     : " << peakX << " cm" << std::endl;
  std::cout << " Dosis en el pico      : " << peakDose << " Gy" << std::endl;
  std::cout << " Dosis en la entrada   : " << entryDose << " Gy" << std::endl;
  std::cout << " Razon pico/entrada    : " << bpRatio << std::endl;
  std::cout << " Edep total (integral) : " << totalEdep_MeV << " MeV" << std::endl;

  // =========================================================================
  // SECCION 3: DISTRIBUCION TRANSVERSAL en 3 profundidades
  // =========================================================================
  std::cout << "\n--- [2/3] Distribución Transversal ---" << std::endl;

  // Tres profundidades de interes:
  //   d1 = entrada del phantom  (~x = -9 cm)
  //   d2 = mitad del rango      (~x = peakX/2)
  //   d3 = pico de Bragg        (x = peakX)
  double depth1 = -9.0;                      // cm — entrada del phantom
  double depth2 = (depth1 + peakX) / 2.0;   // cm — mitad del recorrido
  double depth3 = peakX;                     // cm — pico de Bragg

  double halfSlice = 0.8; // +/- cm alrededor de cada profundidad

  auto makeCut = [&](double xc) -> TString {
    return Form("edep*(volumeName==\"Phantom_phys\" && x_pre>%.2f && x_pre<%.2f)",
                xc - halfSlice, xc + halfSlice);
  };

  // Perfil Y en las 3 profundidades
  TH1D *hY1 = new TH1D("hY1", "Y profile at entry",   80, -8, 8);
  TH1D *hY2 = new TH1D("hY2", "Y profile at mid",     80, -8, 8);
  TH1D *hY3 = new TH1D("hY3", "Y profile at Bragg",   80, -8, 8);

  // Perfil Z en las 3 profundidades
  TH1D *hZ1 = new TH1D("hZ1", "Z profile at entry",   80, -8, 8);
  TH1D *hZ2 = new TH1D("hZ2", "Z profile at mid",     80, -8, 8);
  TH1D *hZ3 = new TH1D("hZ3", "Z profile at Bragg",   80, -8, 8);

  // Mapa 2D Y-Z en el pico
  TH2D *hYZ = new TH2D("hYZ",
    Form("Y-Z Dose Map at Bragg Peak (x = %.1f cm);Y (cm);Z (cm)", depth3),
    50, -7, 7, 50, -7, 7);

  tree->Draw("y_pre>>hY1", makeCut(depth1), "goff");
  tree->Draw("y_pre>>hY2", makeCut(depth2), "goff");
  tree->Draw("y_pre>>hY3", makeCut(depth3), "goff");
  tree->Draw("z_pre>>hZ1", makeCut(depth1), "goff");
  tree->Draw("z_pre>>hZ2", makeCut(depth2), "goff");
  tree->Draw("z_pre>>hZ3", makeCut(depth3), "goff");
  tree->Draw("z_pre:y_pre>>hYZ", makeCut(depth3), "goff");

  // Calcular estadisticas en cada profundidad
  BeamStats sY1 = calcBeamStats(hY1);
  BeamStats sY2 = calcBeamStats(hY2);
  BeamStats sY3 = calcBeamStats(hY3);
  BeamStats sZ1 = calcBeamStats(hZ1);
  BeamStats sZ3 = calcBeamStats(hZ3);

  std::cout << " Profundidad de entrada (x=" << depth1 << " cm):" << std::endl;
  std::cout << "   FWHM_Y = " << sY1.fwhm << " cm,  sigma_Y = " << sY1.sigma << " cm" << std::endl;
  std::cout << " Profundidad media      (x=" << depth2 << " cm):" << std::endl;
  std::cout << "   FWHM_Y = " << sY2.fwhm << " cm,  sigma_Y = " << sY2.sigma << " cm" << std::endl;
  std::cout << " Pico de Bragg         (x=" << depth3 << " cm):" << std::endl;
  std::cout << "   FWHM_Y = " << sY3.fwhm << " cm,  sigma_Y = " << sY3.sigma << " cm" << std::endl;
  std::cout << "   FWHM_Z = " << sZ3.fwhm << " cm,  sigma_Z = " << sZ3.sigma << " cm" << std::endl;

  // Normalizar perfiles a 1 para comparacion visual
  auto normHist = [](TH1D *h) {
    if (h->GetMaximum() > 0)
      h->Scale(1.0 / h->GetMaximum());
  };
  normHist(hY1); normHist(hY2); normHist(hY3);
  normHist(hZ1); normHist(hZ2); normHist(hZ3);

  // =========================================================================
  // SECCION 4: EXPORTAR DATOS CRUDOS A TEXTO
  // =========================================================================
  std::cout << "\n--- [3/3] Exportando datos crudos ---" << std::endl;

  // 4a. Tabla longitudinal (Bragg curve)
  TString rawBraggName = Form("raw_bragg_%.0fMeV.txt", energy);
  {
    std::ofstream out(rawBraggName.Data());
    out << "# Bragg Curve — Energia=" << energy << " MeV, Protones=" << nProtons << "\n";
    out << "# Columnas:\n";
    out << "#   x_cm       : profundidad en phantom (cm) [centro del bin]\n";
    out << "#   dEdx_MeV   : energia depositada total (MeV, suma en el bin)\n";
    out << "#   dEdx_prim  : energia depositada por proton primario (MeV)\n";
    out << "#   dEdx_sec   : energia depositada por secundarios (MeV)\n";
    out << "#   dose_Gy    : dosis total en Gray (por bin)\n";
    out << "#   dose_prim_Gy: dosis del proton primario en Gray\n";
    out << "# Ancho de bin: " << binWidth << " cm\n";
    out << "# Masa por bin: " << mass_kg * 1000.0 << " g\n";
    out << "# Factor MeV->Gy: " << MeV_to_Gy << "\n";
    out << "#\n";
    out << "x_cm\t\tdEdx_MeV\tdEdx_prim\tdEdx_sec\tdose_Gy\t\tdose_prim_Gy\n";

    for (int b = 1; b <= hTotal->GetNbinsX(); b++) {
      double x = hTotal->GetBinCenter(b);
      double tot = hTotal->GetBinContent(b);
      double prim = hPrimary->GetBinContent(b);
      double sec = hSecondary->GetBinContent(b);
      double tot_gy = hTotalGy->GetBinContent(b);
      double prim_gy = hPrimaryGy->GetBinContent(b);
      out << Form("%.4f\t\t%.6e\t%.6e\t%.6e\t%.6e\t%.6e\n",
                  x, tot, prim, sec, tot_gy, prim_gy);
    }
    out.close();
    std::cout << " Bragg raw data -> " << rawBraggName << std::endl;
  }

  // 4b. Tabla transversal en el pico
  TString rawTransName = Form("raw_transverse_%.0fMeV.txt", energy);
  {
    // Desnormalizar hY3 y hZ3 para escribir datos absolutos — reconstruir
    TH1D *hY3abs = new TH1D("hY3abs", "", 80, -8, 8);
    TH1D *hZ3abs = new TH1D("hZ3abs", "", 80, -8, 8);
    tree->Draw("y_pre>>hY3abs", makeCut(depth3), "goff");
    tree->Draw("z_pre>>hZ3abs", makeCut(depth3), "goff");

    std::ofstream out(rawTransName.Data());
    out << "# Transverse Profile at Bragg Peak — x=" << depth3
        << " cm, E=" << energy << " MeV\n";
    out << "# Columnas:\n";
    out << "#   pos_cm     : posicion transversal Y o Z (cm)\n";
    out << "#   dose_Y_au  : dosis en Y (unidades arbitrarias, suma de edep)\n";
    out << "#   dose_Z_au  : dosis en Z (unidades arbitrarias, suma de edep)\n";
    out << "#\n";
    out << "pos_cm\t\tdose_Y_au\tdose_Z_au\n";

    int nT = hY3abs->GetNbinsX();
    for (int b = 1; b <= nT; b++) {
      double pos = hY3abs->GetBinCenter(b);
      double dy = hY3abs->GetBinContent(b);
      double dz = hZ3abs->GetBinContent(b);
      out << Form("%.4f\t\t%.6e\t%.6e\n", pos, dy, dz);
    }
    out.close();
    std::cout << " Transverse raw data -> " << rawTransName << std::endl;
    delete hY3abs;
    delete hZ3abs;
  }

  // =========================================================================
  // SECCION 5: GRAFICOS — Panel longitudinal
  // =========================================================================
  TCanvas *c1 = new TCanvas("c1", "Longitudinal Distribution", 1600, 600);
  c1->Divide(3, 1);

  // Panel 1: Dosis en MeV — todas las contribuciones
  c1->cd(1);
  hTotal->SetTitle(Form("Bragg Curve — %.0f MeV (%d protons);Depth (cm);dE/dx (MeV/cm)", energy, nProtons));
  hTotal->SetLineColor(kBlack);
  hTotal->SetLineWidth(2);
  hTotal->GetXaxis()->SetRangeUser(-12, xMax);
  hTotal->SetMinimum(0);
  hTotal->Draw("HIST");

  hPrimary->SetLineColor(kBlue + 1);
  hPrimary->SetLineWidth(2);
  hPrimary->SetFillColorAlpha(kBlue + 1, 0.15);
  hPrimary->Draw("HIST SAME");

  hSecondary->SetLineColor(kRed + 1);
  hSecondary->SetLineWidth(2);
  hSecondary->SetLineStyle(2);
  hSecondary->Draw("HIST SAME");

  TLine *lPeak1 = new TLine(peakX, 0, peakX, hPrimary->GetMaximum());
  lPeak1->SetLineColor(kGreen + 2);
  lPeak1->SetLineWidth(2);
  lPeak1->SetLineStyle(3);
  lPeak1->Draw();

  TLegend *leg1 = new TLegend(0.55, 0.65, 0.88, 0.88);
  leg1->SetBorderSize(0);
  leg1->SetFillStyle(0);
  leg1->AddEntry(hTotal, "Total", "l");
  leg1->AddEntry(hPrimary, "Primary proton", "f");
  leg1->AddEntry(hSecondary, "Secondaries", "l");
  leg1->AddEntry(lPeak1, Form("Peak: %.2f cm", peakX), "l");
  leg1->Draw();

  // Panel 2: Dosis en Gray — con metricas
  c1->cd(2);
  hTotalGy->SetTitle(Form("Dose — %.0f MeV;Depth (cm);Dose (Gy)", energy));
  hTotalGy->SetLineColor(kBlack);
  hTotalGy->SetLineWidth(2);
  hTotalGy->GetXaxis()->SetRangeUser(-12, xMax);
  hTotalGy->SetMinimum(0);
  hTotalGy->Draw("HIST");

  hPrimaryGy->SetLineColor(kBlue + 1);
  hPrimaryGy->SetLineWidth(2);
  hPrimaryGy->SetFillColorAlpha(kBlue + 1, 0.15);
  hPrimaryGy->Draw("HIST SAME");

  hSecondaryGy->SetLineColor(kRed + 1);
  hSecondaryGy->SetLineWidth(2);
  hSecondaryGy->SetLineStyle(2);
  hSecondaryGy->Draw("HIST SAME");

  TLine *lPeak2 = new TLine(peakX, 0, peakX, peakDose);
  lPeak2->SetLineColor(kGreen + 2);
  lPeak2->SetLineWidth(2);
  lPeak2->SetLineStyle(2);
  lPeak2->Draw();

  // Linea de dosis entrada para mostrar razon BP/E
  TLine *lEntry = new TLine(depth1, entryDose, peakX, entryDose);
  lEntry->SetLineColor(kOrange + 2);
  lEntry->SetLineWidth(1);
  lEntry->SetLineStyle(3);
  lEntry->Draw();

  TLegend *leg2 = new TLegend(0.48, 0.55, 0.88, 0.88);
  leg2->SetBorderSize(0);
  leg2->SetFillStyle(0);
  leg2->AddEntry(hTotalGy, "Total dose", "l");
  leg2->AddEntry(hPrimaryGy, "Primary proton", "f");
  leg2->AddEntry(hSecondaryGy, "Secondaries", "l");
  leg2->AddEntry(lPeak2, Form("Peak: x=%.2f cm", peakX), "l");
  leg2->AddEntry(lPeak2, Form("D_peak=%.2e Gy", peakDose), "");
  leg2->AddEntry(lEntry, Form("BP/Entrance = %.1f", bpRatio), "l");
  leg2->Draw();

  // Panel 3: Dosis primaria normalizada — para mostrar forma pura de Bragg
  c1->cd(3);
  TH1D *hNorm = (TH1D *)hPrimaryGy->Clone("hNorm");
  if (peakDose > 0)
    hNorm->Scale(1.0 / peakDose);
  hNorm->SetTitle(Form("Normalized Bragg — %.0f MeV;Depth (cm);D/D_max", energy));
  hNorm->SetLineColor(kBlue + 1);
  hNorm->SetLineWidth(3);
  hNorm->SetFillColorAlpha(kBlue + 1, 0.2);
  hNorm->GetXaxis()->SetRangeUser(-12, xMax);
  hNorm->SetMinimum(0);
  hNorm->SetMaximum(1.3);
  hNorm->Draw("HIST");

  // Linea en 100% (pico)
  TLine *l100 = new TLine(-12, 1.0, xMax, 1.0);
  l100->SetLineColor(kGray + 2);
  l100->SetLineStyle(3);
  l100->Draw();

  // Linea en 50% (para referencia)
  TLine *l50 = new TLine(-12, 0.5, xMax, 0.5);
  l50->SetLineColor(kGray + 2);
  l50->SetLineStyle(3);
  l50->Draw();

  TLatex lat;
  lat.SetNDC();
  lat.SetTextSize(0.035);
  lat.SetTextColor(kGray + 2);
  lat.DrawLatex(0.75, 0.73, "100%");
  lat.DrawLatex(0.75, 0.46, "50%");

  TLegend *leg3 = new TLegend(0.13, 0.7, 0.55, 0.88);
  leg3->SetBorderSize(0);
  leg3->SetFillStyle(0);
  leg3->AddEntry(hNorm, "Primary proton (norm.)", "f");
  leg3->AddEntry(lPeak2, Form("Peak at x = %.2f cm", peakX), "");
  leg3->Draw();

  TString outLong = Form("complete_longitudinal_%.0fMeV.png", energy);
  c1->SaveAs(outLong);
  std::cout << "\n Plot longitudinal -> " << outLong << std::endl;

  // =========================================================================
  // SECCION 6: GRAFICOS — Panel transversal
  // =========================================================================
  TCanvas *c2 = new TCanvas("c2", "Transverse Distribution", 1600, 700);
  c2->Divide(4, 1);

  // Colores por profundidad
  int col1 = kGreen + 2;
  int col2 = kOrange + 2;
  int col3 = kBlue + 1;

  // Panel 1: Perfiles Y en las 3 profundidades superpuestos
  c2->cd(1);
  hY3->SetTitle("Y Profiles — 3 Depths;Y (cm);Dose (norm.)");
  hY3->SetLineColor(col3);
  hY3->SetLineWidth(3);
  hY3->SetMinimum(0);
  hY3->SetMaximum(1.2);
  hY3->Draw("HIST");

  hY2->SetLineColor(col2);
  hY2->SetLineWidth(2);
  hY2->SetLineStyle(2);
  hY2->Draw("HIST SAME");

  hY1->SetLineColor(col1);
  hY1->SetLineWidth(2);
  hY1->SetLineStyle(3);
  hY1->Draw("HIST SAME");

  TLegend *legY = new TLegend(0.13, 0.60, 0.88, 0.88);
  legY->SetBorderSize(0);
  legY->SetFillStyle(0);
  legY->AddEntry(hY1, Form("Entry  x=%.1f cm | FWHM=%.2f cm", depth1, sY1.fwhm), "l");
  legY->AddEntry(hY2, Form("Mid    x=%.1f cm | FWHM=%.2f cm", depth2, sY2.fwhm), "l");
  legY->AddEntry(hY3, Form("Bragg  x=%.1f cm | FWHM=%.2f cm", depth3, sY3.fwhm), "l");
  legY->Draw();

  // Panel 2: Perfiles Z en las 3 profundidades superpuestos
  c2->cd(2);
  hZ3->SetTitle("Z Profiles — 3 Depths;Z (cm);Dose (norm.)");
  hZ3->SetLineColor(col3);
  hZ3->SetLineWidth(3);
  hZ3->SetMinimum(0);
  hZ3->SetMaximum(1.2);
  hZ3->Draw("HIST");

  hZ2->SetLineColor(col2);
  hZ2->SetLineWidth(2);
  hZ2->SetLineStyle(2);
  hZ2->Draw("HIST SAME");

  hZ1->SetLineColor(col1);
  hZ1->SetLineWidth(2);
  hZ1->SetLineStyle(3);
  hZ1->Draw("HIST SAME");

  TLegend *legZ = new TLegend(0.13, 0.60, 0.88, 0.88);
  legZ->SetBorderSize(0);
  legZ->SetFillStyle(0);
  legZ->AddEntry(hZ1, Form("Entry  x=%.1f cm | FWHM=%.2f cm", depth1, sZ1.fwhm), "l");
  legZ->AddEntry(hZ2, Form("Mid    x=%.1f cm", depth2), "l");
  legZ->AddEntry(hZ3, Form("Bragg  x=%.1f cm | FWHM=%.2f cm", depth3, sZ3.fwhm), "l");
  legZ->Draw();

  // Panel 3: Mapa 2D Y-Z en el pico
  c2->cd(3);
  gPad->SetRightMargin(0.18);
  hYZ->SetTitle(Form("Y-Z Map at Bragg Peak;Y (cm);Z (cm)"));
  hYZ->Draw("COLZ");

  // Panel 4: Comparacion Y vs Z en el pico
  c2->cd(4);
  hY3->SetTitle(Form("Y vs Z Profile at Peak (x=%.1f cm);Position (cm);Dose (norm.)", depth3));
  hY3->SetLineColor(kBlue + 1);
  hY3->SetLineWidth(3);
  hY3->Draw("HIST");

  hZ3->SetLineColor(kRed + 1);
  hZ3->SetLineWidth(3);
  hZ3->SetLineStyle(2);
  hZ3->Draw("HIST SAME");

  TLegend *legYZ = new TLegend(0.13, 0.70, 0.88, 0.88);
  legYZ->SetBorderSize(0);
  legYZ->SetFillStyle(0);
  legYZ->AddEntry(hY3, Form("Y — FWHM=%.2f cm, sigma=%.2f cm", sY3.fwhm, sY3.sigma), "l");
  legYZ->AddEntry(hZ3, Form("Z — FWHM=%.2f cm, sigma=%.2f cm", sZ3.fwhm, sZ3.sigma), "l");
  legYZ->Draw();

  TString outTrans = Form("complete_transverse_%.0fMeV.png", energy);
  c2->SaveAs(outTrans);
  std::cout << " Plot transversal  -> " << outTrans << std::endl;

  // =========================================================================
  // SECCION 7: RESUMEN FINAL EN PANTALLA
  // =========================================================================
  std::cout << "\n============================================================" << std::endl;
  std::cout << "   RESUMEN DE RESULTADOS" << std::endl;
  std::cout << "============================================================" << std::endl;
  std::cout << " Energia del haz          : " << energy << " MeV" << std::endl;
  std::cout << " Numero de protones       : " << nProtons << std::endl;
  std::cout << " Total steps en TTree     : " << totalSteps << std::endl;
  std::cout << "------------------------------------------------------------" << std::endl;
  std::cout << " DISTRIBUCION LONGITUDINAL:" << std::endl;
  std::cout << "   Posicion del pico       : " << peakX << " cm" << std::endl;
  std::cout << "   Dosis en el pico        : " << peakDose << " Gy" << std::endl;
  std::cout << "   Dosis en la entrada     : " << entryDose << " Gy" << std::endl;
  std::cout << "   Razon pico/entrada (BP) : " << bpRatio << std::endl;
  std::cout << "------------------------------------------------------------" << std::endl;
  std::cout << " DISTRIBUCION TRANSVERSAL (en el pico, x=" << depth3 << " cm):" << std::endl;
  std::cout << "   FWHM_Y = " << sY3.fwhm << " cm   sigma_Y = " << sY3.sigma << " cm" << std::endl;
  std::cout << "   FWHM_Z = " << sZ3.fwhm << " cm   sigma_Z = " << sZ3.sigma << " cm" << std::endl;
  std::cout << "   Media_Y = " << sY3.mean << " cm   Media_Z = " << sZ3.mean << " cm" << std::endl;
  std::cout << "------------------------------------------------------------" << std::endl;
  std::cout << " ENSANCHAMIENTO LATERAL (MCS — Multiple Coulomb Scattering):" << std::endl;
  std::cout << "   FWHM_Y entrada (x=" << depth1 << " cm) : " << sY1.fwhm << " cm" << std::endl;
  std::cout << "   FWHM_Y mitad   (x=" << Form("%.1f", depth2) << " cm) : " << sY2.fwhm << " cm" << std::endl;
  std::cout << "   FWHM_Y pico    (x=" << Form("%.1f", depth3) << " cm) : " << sY3.fwhm << " cm" << std::endl;
  std::cout << "------------------------------------------------------------" << std::endl;
  std::cout << " ARCHIVOS GENERADOS:" << std::endl;
  std::cout << "   " << outLong << std::endl;
  std::cout << "   " << outTrans << std::endl;
  std::cout << "   " << rawBraggName << std::endl;
  std::cout << "   " << rawTransName << std::endl;
  std::cout << "============================================================\n" << std::endl;

  f->Close();
}
