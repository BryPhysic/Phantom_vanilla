// ============================================================================
// single_transverse.C — Analisis de Perfil Transversal
// ============================================================================
//
// DESCRIPCION:
//   Analiza la distribucion de dosis en los ejes transversales Y y Z
//   a la profundidad del pico de Bragg. Calcula FWHM, sigma, penumbra
//   y exporta los datos crudos a un archivo de texto.
//
// FISICA:
//   El ensanchamiento lateral del haz se debe principalmente al
//   Multiple Coulomb Scattering (MCS), descrito por la teoria de Highland:
//
//     theta_0 = (13.6 MeV / beta*p) * z * sqrt(x/X0) * [1 + 0.038*ln(x/X0)]
//
//   donde X0 = 36.08 cm para agua. El perfil transversal resultante
//   es aproximadamente gaussiano en el eje central, con colas debidas
//   a reacciones nucleares.
//
//   PENUMBRA: distancia entre el 20% y el 80% de la dosis maxima en el borde
//   del campo. Un valor tipico para protones en agua a 150 MeV es ~3-5 mm.
//
// USO:
//   root -l 'single_transverse.C("../build/output/raw_150MeV_200000evts_run0.root")'
//   root -l single_transverse.C      <- usa archivo por defecto
//
// SALIDAS:
//   transverse_[E]MeV.png            — Graficas del perfil transversal
//   raw_transverse_[E]MeV.txt        — Datos crudos Y, Z y 2D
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

// Calcula penumbra (distancia entre porcentaje bajo y alto de la dosis max)
// Convencion clinica: 20%-80% en el borde del campo
double calcPenumbra(TH1D *h, double fracLow = 0.20, double fracHigh = 0.80) {
  if (!h || h->GetMaximum() <= 0) return -1.;
  double maxVal = h->GetMaximum();
  // Buscar en el flanco derecho (desde el maximo hacia la derecha)
  int peakBin = h->GetMaximumBin();
  int bHigh = -1, bLow = -1;
  for (int b = peakBin; b <= h->GetNbinsX(); b++) {
    if (bHigh < 0 && h->GetBinContent(b) <= maxVal * fracHigh) bHigh = b;
    if (bLow  < 0 && h->GetBinContent(b) <= maxVal * fracLow)  bLow  = b;
    if (bHigh >= 0 && bLow >= 0) break;
  }
  if (bHigh < 0 || bLow < 0) return -1.;
  return h->GetBinCenter(bLow) - h->GetBinCenter(bHigh);
}

// ============================================================================
void single_transverse(
    TString filename = "../build/output/raw_150MeV_200000evts_run0.root") {

  gStyle->SetOptStat(0);
  gStyle->SetPalette(kRainBow);
  gStyle->SetTitleFont(42, "XYT");
  gStyle->SetLabelFont(42, "XY");
  gStyle->SetFrameLineWidth(2);
  gStyle->SetPadGridX(kTRUE);
  gStyle->SetPadGridY(kTRUE);
  gStyle->SetPadLeftMargin(0.13);
  gStyle->SetPadBottomMargin(0.13);

  // =========================================================================
  // Extraer energia del nombre del archivo
  // =========================================================================
  TString energyStr = filename;
  if (energyStr.Contains("raw_")) {
    energyStr = energyStr(energyStr.Index("raw_") + 4, 10);
    energyStr = energyStr(0, energyStr.Index("MeV"));
  }
  double energy = energyStr.Atof();

  std::cout << "\n============================================================"
            << std::endl;
  std::cout << "   SINGLE TRANSVERSE PROFILE ANALYSIS" << std::endl;
  std::cout << "============================================================"
            << std::endl;
  std::cout << " Archivo : " << filename << std::endl;
  std::cout << " Energia : " << energy << " MeV" << std::endl;

  // =========================================================================
  // Abrir archivo ROOT
  // =========================================================================
  TFile *f = TFile::Open(filename);
  if (!f || f->IsZombie()) {
    std::cout << "ERROR: No se puede abrir: " << filename << std::endl;
    return;
  }
  TTree *tree = (TTree *)f->Get("raw_data");
  if (!tree) {
    std::cout << "ERROR: TTree 'raw_data' no encontrado." << std::endl;
    f->Close();
    return;
  }
  std::cout << " Steps totales: " << tree->GetEntries() << std::endl;

  // =========================================================================
  // Encontrar la posicion del pico de Bragg
  // =========================================================================
  TH1D *hTemp = new TH1D("hTemp", "", 200, -15, 35);
  tree->Draw("x_pre>>hTemp", "edep*(volumeName==\"Phantom_phys\")", "goff");
  hTemp->GetXaxis()->SetRangeUser(-5, 20);
  int peakBin = hTemp->GetMaximumBin();
  double peakX = hTemp->GetBinCenter(peakBin);
  std::cout << " Pico de Bragg en X = " << peakX << " cm" << std::endl;
  delete hTemp;

  double halfSlice = 1.0; // +/- cm alrededor del pico para integrar

  TString cutPeak = Form(
    "edep*(volumeName==\"Phantom_phys\" && x_pre>%.2f && x_pre<%.2f)",
    peakX - halfSlice, peakX + halfSlice);

  // =========================================================================
  // Crear histogramas
  // =========================================================================
  int nBinsT = 100;
  double yMin = -8., yMax = 8.;

  TH1D *hY = new TH1D("hY",
    Form("Y Profile at Bragg Peak (%.0f MeV, x=%.1f cm);Y (cm);Dose (a.u.)",
         energy, peakX),
    nBinsT, yMin, yMax);

  TH1D *hZ = new TH1D("hZ",
    Form("Z Profile at Bragg Peak (%.0f MeV, x=%.1f cm);Z (cm);Dose (a.u.)",
         energy, peakX),
    nBinsT, yMin, yMax);

  TH2D *hYZ = new TH2D("hYZ",
    Form("Y-Z Dose Map at Bragg Peak (%.0f MeV, x=%.1f cm);Y (cm);Z (cm)",
         energy, peakX),
    60, -7, 7, 60, -7, 7);

  // Perfil Y solo proton primario (para comparacion)
  TString cutPrimary = Form(
    "edep*(volumeName==\"Phantom_phys\" && x_pre>%.2f && x_pre<%.2f && particleName==\"proton\" && parentID==0)",
    peakX - halfSlice, peakX + halfSlice);

  TH1D *hYprim = new TH1D("hYprim", "", nBinsT, yMin, yMax);

  tree->Draw("y_pre>>hY",     cutPeak,    "goff");
  tree->Draw("z_pre>>hZ",     cutPeak,    "goff");
  tree->Draw("z_pre:y_pre>>hYZ", cutPeak, "goff");
  tree->Draw("y_pre>>hYprim", cutPrimary, "goff");

  // =========================================================================
  // Calcular estadisticas
  // =========================================================================

  // FWHM
  double maxY = hY->GetMaximum();
  int bLeftY  = hY->FindFirstBinAbove(maxY / 2.0);
  int bRightY = hY->FindLastBinAbove(maxY / 2.0);
  double fwhmY = hY->GetBinCenter(bRightY) - hY->GetBinCenter(bLeftY);

  double maxZ = hZ->GetMaximum();
  int bLeftZ  = hZ->FindFirstBinAbove(maxZ / 2.0);
  int bRightZ = hZ->FindLastBinAbove(maxZ / 2.0);
  double fwhmZ = hZ->GetBinCenter(bRightZ) - hZ->GetBinCenter(bLeftZ);

  // Sigma (desviacion estandar ponderada)
  double sumW = 0., sumWy = 0., sumWy2 = 0.;
  for (int b = 1; b <= hY->GetNbinsX(); b++) {
    double y = hY->GetBinCenter(b), w = hY->GetBinContent(b);
    sumW += w; sumWy += w * y; sumWy2 += w * y * y;
  }
  double meanY = (sumW > 0) ? sumWy / sumW : 0.;
  double sigmaY = (sumW > 0 && sumWy2 / sumW - meanY * meanY > 0)
                  ? TMath::Sqrt(sumWy2 / sumW - meanY * meanY) : 0.;

  // Penumbra 20%-80%
  double penumbraY = calcPenumbra(hY);
  double penumbraZ = calcPenumbra(hZ);

  std::cout << "\n RESULTADOS TRANSVERSALES en x=" << peakX << " cm:" << std::endl;
  std::cout << " -----------------------------------------------" << std::endl;
  std::cout << " FWHM_Y        : " << Form("%.3f", fwhmY) << " cm" << std::endl;
  std::cout << " FWHM_Z        : " << Form("%.3f", fwhmZ) << " cm" << std::endl;
  std::cout << " sigma_Y       : " << Form("%.3f", sigmaY) << " cm" << std::endl;
  std::cout << " Media_Y       : " << Form("%.3f", meanY) << " cm" << std::endl;
  if (penumbraY > 0)
    std::cout << " Penumbra_Y (20-80%) : " << Form("%.3f", penumbraY) << " cm = "
              << Form("%.1f", penumbraY * 10) << " mm" << std::endl;
  if (penumbraZ > 0)
    std::cout << " Penumbra_Z (20-80%) : " << Form("%.3f", penumbraZ) << " cm = "
              << Form("%.1f", penumbraZ * 10) << " mm" << std::endl;
  std::cout << " -----------------------------------------------" << std::endl;

  // =========================================================================
  // Exportar datos crudos a texto
  // =========================================================================
  TString rawName = Form("raw_transverse_%.0fMeV.txt", energy);
  {
    std::ofstream out(rawName.Data());
    out << "# Transverse Profile — Energia=" << energy
        << " MeV, Pico en x=" << peakX << " cm\n";
    out << "# Slice: x en [" << peakX - halfSlice << ", "
        << peakX + halfSlice << "] cm\n";
    out << "# FWHM_Y=" << Form("%.3f", fwhmY)
        << " cm  FWHM_Z=" << Form("%.3f", fwhmZ) << " cm\n";
    out << "# sigma_Y=" << Form("%.3f", sigmaY) << " cm\n";
    out << "#\n";
    out << "# pos_cm\t\tdose_Y\t\t\tdose_Z\n";

    int nT = hY->GetNbinsX();
    for (int b = 1; b <= nT; b++) {
      double pos = hY->GetBinCenter(b);
      double dy = hY->GetBinContent(b);
      double dz = hZ->GetBinContent(b);
      out << Form("%.4f\t\t%.6e\t\t%.6e\n", pos, dy, dz);
    }
    out.close();
    std::cout << " Raw data -> " << rawName << std::endl;
  }

  // =========================================================================
  // Graficas
  // =========================================================================
  // Estilo
  hY->SetLineColor(kBlue + 1);
  hY->SetLineWidth(3);
  hY->SetFillColorAlpha(kBlue + 1, 0.15);

  hZ->SetLineColor(kRed + 1);
  hZ->SetLineWidth(3);
  hZ->SetFillColorAlpha(kRed + 1, 0.15);

  hYprim->SetLineColor(kGreen + 2);
  hYprim->SetLineWidth(2);
  hYprim->SetLineStyle(2);

  TCanvas *c1 = new TCanvas("c1", "Transverse Profile", 1600, 550);
  c1->Divide(4, 1);

  // Panel 1: Perfil Y con estadisticas
  c1->cd(1);
  hY->SetMinimum(0);
  hY->Draw("HIST");
  hYprim->Draw("HIST SAME");

  // Linea FWHM
  TLine *lHalfY = new TLine(yMin, maxY / 2.0, yMax, maxY / 2.0);
  lHalfY->SetLineColor(kGray + 2);
  lHalfY->SetLineStyle(3);
  lHalfY->Draw();

  TLine *lLeftY = new TLine(hY->GetBinCenter(bLeftY), 0,
                             hY->GetBinCenter(bLeftY), maxY / 2.0);
  lLeftY->SetLineColor(kGray + 2);
  lLeftY->SetLineStyle(3);
  lLeftY->Draw();

  TLine *lRightY = new TLine(hY->GetBinCenter(bRightY), 0,
                              hY->GetBinCenter(bRightY), maxY / 2.0);
  lRightY->SetLineColor(kGray + 2);
  lRightY->SetLineStyle(3);
  lRightY->Draw();

  TLegend *legY = new TLegend(0.13, 0.60, 0.88, 0.88);
  legY->SetBorderSize(0);
  legY->SetFillStyle(0);
  legY->AddEntry(hY, "All particles (Y)", "f");
  legY->AddEntry(hYprim, "Primary proton", "l");
  legY->AddEntry(lHalfY, Form("FWHM_Y = %.3f cm", fwhmY), "l");
  legY->AddEntry((TObject *)0, Form("sigma_Y = %.3f cm", sigmaY), "");
  if (penumbraY > 0)
    legY->AddEntry((TObject *)0, Form("Penumbra = %.1f mm", penumbraY * 10), "");
  legY->Draw();

  // Panel 2: Perfil Z con estadisticas
  c1->cd(2);
  hZ->SetMinimum(0);
  hZ->Draw("HIST");

  TLine *lHalfZ = new TLine(yMin, maxZ / 2.0, yMax, maxZ / 2.0);
  lHalfZ->SetLineColor(kGray + 2);
  lHalfZ->SetLineStyle(3);
  lHalfZ->Draw();

  TLegend *legZ = new TLegend(0.13, 0.68, 0.88, 0.88);
  legZ->SetBorderSize(0);
  legZ->SetFillStyle(0);
  legZ->AddEntry(hZ, "All particles (Z)", "f");
  legZ->AddEntry(lHalfZ, Form("FWHM_Z = %.3f cm", fwhmZ), "l");
  if (penumbraZ > 0)
    legZ->AddEntry((TObject *)0, Form("Penumbra = %.1f mm", penumbraZ * 10), "");
  legZ->Draw();

  // Panel 3: Mapa 2D Y-Z
  c1->cd(3);
  gPad->SetRightMargin(0.18);
  hYZ->SetTitle(Form("Y-Z at Bragg Peak (%.0f MeV);Y (cm);Z (cm)", energy));
  hYZ->Draw("COLZ");

  // Panel 4: Comparacion Y vs Z (normalizados)
  c1->cd(4);
  TH1D *hYnorm = (TH1D *)hY->Clone("hYnorm");
  TH1D *hZnorm = (TH1D *)hZ->Clone("hZnorm");
  if (maxY > 0) hYnorm->Scale(1.0 / maxY);
  if (maxZ > 0) hZnorm->Scale(1.0 / maxZ);

  hYnorm->SetTitle(Form("Y vs Z Profile (norm.) at x=%.1f cm;Position (cm);D/D_max", peakX));
  hYnorm->SetMinimum(0);
  hYnorm->SetMaximum(1.2);
  hYnorm->Draw("HIST");
  hZnorm->Draw("HIST SAME");

  // Linea en 50% para referencia
  TLine *l50 = new TLine(yMin, 0.5, yMax, 0.5);
  l50->SetLineColor(kGray + 2);
  l50->SetLineStyle(3);
  l50->Draw();

  TLegend *legYZ = new TLegend(0.13, 0.68, 0.88, 0.88);
  legYZ->SetBorderSize(0);
  legYZ->SetFillStyle(0);
  legYZ->AddEntry(hYnorm, Form("Y — FWHM=%.2f cm", fwhmY), "f");
  legYZ->AddEntry(hZnorm, Form("Z — FWHM=%.2f cm", fwhmZ), "f");
  legYZ->Draw();

  TString outName = Form("transverse_%.0fMeV.png", energy);
  c1->SaveAs(outName);

  std::cout << " Plot -> " << outName << std::endl;
  std::cout << "============================================================\n"
            << std::endl;

  f->Close();
}
