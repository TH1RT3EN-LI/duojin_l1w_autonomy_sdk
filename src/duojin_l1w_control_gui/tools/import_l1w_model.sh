#!/usr/bin/env bash

set -euo pipefail

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
project_dir="$(cd -- "${script_dir}/.." && pwd)"
repository_root="$(cd -- "${project_dir}/../.." && pwd)"
paw_model_dir="${1:-${repository_root}/../Paw/L1-W}"
output_dir="${project_dir}/app/qml/assets/l1w"
mesh_output_dir="${output_dir}/meshes"

if [[ ! -f "${paw_model_dir}/urdf/xg_wheel_su.urdf" ]]; then
    echo "L1W URDF not found: ${paw_model_dir}/urdf/xg_wheel_su.urdf" >&2
    exit 1
fi

balsam_bin="${BALSAM:-$(command -v balsam || true)}"
if [[ -z "${balsam_bin}" && -x /usr/lib/qt6/bin/balsam ]]; then
    balsam_bin=/usr/lib/qt6/bin/balsam
fi
if [[ -z "${balsam_bin}" ]]; then
    echo "Qt Quick 3D balsam was not found. Run this script in the development image." >&2
    exit 1
fi

mkdir -p "${mesh_output_dir}"

visual_meshes=(
    BASE_LINK.STL
    FBL_ABAD_LINK.STL FBL_HIP_LINK.STL FBL_KNEE_LINK.STL
    FBL_FOOT_LINK_INNER_VISUAL.STL FBL_FOOT_LINK_OUTER_VISUAL.STL
    FAR_ABAD_LINK.STL FAR_HIP_LINK.STL FAR_KNEE_LINK.STL
    FAR_FOOT_LINK_INNER_VISUAL.STL FAR_FOOT_LINK_OUTER_VISUAL.STL
    RAR_ABAD_LINK.STL RAR_HIP_LINK.STL RAR_KNEE_LINK.STL
    RAR_FOOT_LINK_INNER_VISUAL.STL RAR_FOOT_LINK_OUTER_VISUAL.STL
    RBL_ABAD_LINK.STL RBL_HIP_LINK.STL RBL_KNEE_LINK.STL
    RBL_FOOT_LINK_INNER_VISUAL.STL RBL_FOOT_LINK_OUTER_VISUAL.STL
    SSZ_UPER_LINK_BODY.STL SSZ_LIDAR_BODY.STL SSZ_LIDAR_COVER.STL
    SSZ_RTK_A_UPPER.STL SSZ_RTK_A_BASE.STL
    SSZ_RTK_B_UPPER.STL SSZ_RTK_B_BASE.STL
)

temporary_dir="$(mktemp -d)"
trap 'rm -rf "${temporary_dir}"' EXIT
decimated_dir="${temporary_dir}/decimated"
mkdir -p "${decimated_dir}"

blender_bin="${BLENDER:-$(command -v blender || true)}"
if [[ -n "${blender_bin}" ]]; then
    "${blender_bin}" --background --factory-startup \
        --python "${script_dir}/decimate_l1w_meshes.py" -- \
        "${paw_model_dir}/meshes" "${decimated_dir}" "${visual_meshes[@]}"
else
    echo "Blender was not found; importing full-resolution L1W meshes." >&2
    for mesh in "${visual_meshes[@]}"; do
        cp "${paw_model_dir}/meshes/${mesh}" "${decimated_dir}/${mesh}"
    done
fi

for mesh in "${visual_meshes[@]}"; do
    source_mesh="${paw_model_dir}/meshes/${mesh}"
    target_name="$(printf '%s' "${mesh%.STL}" | tr '[:upper:]' '[:lower:]')"
    if [[ ! -f "${source_mesh}" ]]; then
        echo "Referenced L1W visual mesh not found: ${source_mesh}" >&2
        exit 1
    fi
    part_output_dir="${temporary_dir}/${target_name}"
    mkdir -p "${part_output_dir}"
    QT_QPA_PLATFORM=offscreen "${balsam_bin}" -o "${part_output_dir}" \
        "${decimated_dir}/${mesh}" >/dev/null
    generated_mesh="$(find "${part_output_dir}" -type f -name '*.mesh' -print -quit)"
    if [[ -z "${generated_mesh}" ]]; then
        echo "balsam did not generate a Quick 3D mesh for ${mesh}" >&2
        exit 1
    fi
    cp "${generated_mesh}" "${mesh_output_dir}/${target_name}.mesh"
done

cp "${paw_model_dir}/urdf/xg_wheel_su.urdf" "${output_dir}/xg_wheel_su.urdf"

echo "Imported ${#visual_meshes[@]} L1W visual meshes into ${mesh_output_dir}"
